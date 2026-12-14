// SPDX-License-Identifier: GPL-3.0-or-later
// G65 — UNUserNotificationCenter. 08 §5: it needs a bundled, signed app; a
// bare executable has no bundle identifier, and asking the centre for itself
// then throws. So the bundle is checked first, and without one nothing here
// is created (NotificationService::create says why instead).
//
// Permission is asked for the first time a notification is actually about
// to be shown, not at launch: the system's question then arrives with an
// answer to "why is it asking?" on screen.

#include "aloha/platform/NotificationService.h"

#include <QPointer>

#import <Foundation/Foundation.h>
#import <UserNotifications/UserNotifications.h>

namespace aloha::platform {
class MacNotificationService;
}

@interface AlohaNotificationDelegate : NSObject <UNUserNotificationCenterDelegate>
@property(nonatomic, assign) aloha::platform::MacNotificationService* owner;
@end

namespace aloha::platform {

class MacNotificationService : public NotificationService {
public:
    MacNotificationService()
    {
        delegate_ = [[AlohaNotificationDelegate alloc] init];
        delegate_.owner = this;
        // Set before the app finishes launching, so a click that launched
        // it is delivered too.
        UNUserNotificationCenter.currentNotificationCenter.delegate = delegate_;
        // The delegate outlives this object inside the block; its owner is
        // cleared on destruction, which is what the answer checks.
        AlohaNotificationDelegate* delegate = delegate_;
        [UNUserNotificationCenter.currentNotificationCenter
            getNotificationSettingsWithCompletionHandler:^(UNNotificationSettings* settings) {
                const UNAuthorizationStatus status = settings.authorizationStatus;
                dispatch_async(dispatch_get_main_queue(), ^{
                    if (delegate.owner != nullptr) {
                        delegate.owner->setAuthorization(status);
                    }
                });
            }];
    }

    ~MacNotificationService() override
    {
        delegate_.owner = nullptr;
        if (UNUserNotificationCenter.currentNotificationCenter.delegate == delegate_) {
            UNUserNotificationCenter.currentNotificationCenter.delegate = nil;
        }
    }

    [[nodiscard]] bool available() const override { return !denied_; }

    [[nodiscard]] QString unavailableReason() const override
    {
        return denied_ ? QObject::tr("Notifications are turned off for Aloha Social in "
                                     "System Settings → Notifications.")
                       : QString();
    }

    void post(const DesktopNotification& n) override
    {
        if (denied_) {
            return;
        }
        if (!authorised_) {
            pending_.append(n);
            requestAuthorisation();
            return;
        }
        deliver(n);
    }

    void withdraw(const QString& key) override
    {
        NSString* identifier = key.toNSString();
        [UNUserNotificationCenter.currentNotificationCenter
            removeDeliveredNotificationsWithIdentifiers:@[ identifier ]];
        [UNUserNotificationCenter.currentNotificationCenter
            removePendingNotificationRequestsWithIdentifiers:@[ identifier ]];
    }

    void emitActivated(const QString& target) { Q_EMIT activated(target); }

    void setAuthorization(UNAuthorizationStatus status)
    {
        const bool wasDenied = denied_;
        authorised_ = status == UNAuthorizationStatusAuthorized
                   || status == UNAuthorizationStatusProvisional;
        denied_ = status == UNAuthorizationStatusDenied;
        if (wasDenied != denied_) {
            Q_EMIT availabilityChanged();
        }
    }

private:
    void requestAuthorisation()
    {
        if (asking_) {
            return;
        }
        asking_ = true;
        QPointer<NotificationService> self(this);
        [UNUserNotificationCenter.currentNotificationCenter
            requestAuthorizationWithOptions:(UNAuthorizationOptionAlert
                                             | UNAuthorizationOptionSound)
                          completionHandler:^(BOOL granted, NSError*) {
                              dispatch_async(dispatch_get_main_queue(), ^{
                                  if (self.isNull()) {
                                      return;
                                  }
                                  asking_ = false;
                                  setAuthorization(granted ? UNAuthorizationStatusAuthorized
                                                           : UNAuthorizationStatusDenied);
                                  const QList<DesktopNotification> waiting = pending_;
                                  pending_.clear();
                                  if (granted) {
                                      for (const DesktopNotification& n : waiting) {
                                          deliver(n);
                                      }
                                  }
                              });
                          }];
    }

    static void deliver(const DesktopNotification& n)
    {
        UNMutableNotificationContent* content = [[UNMutableNotificationContent alloc] init];
        content.title = n.title.toNSString();
        content.body = n.body.toNSString();
        if (!n.subtitle.isEmpty()) {
            content.subtitle = n.subtitle.toNSString();
        }
        if (!n.threadId.isEmpty()) {
            content.threadIdentifier = n.threadId.toNSString();
        }
        content.userInfo = @{@"target" : n.target.toNSString()};
        // 08 §5 — mentions interrupt and sound; likes, boosts and follows
        // arrive quietly in Notification Centre.
        if (n.urgent) {
            content.sound = UNNotificationSound.defaultSound;
            content.interruptionLevel = UNNotificationInterruptionLevelActive;
        } else {
            content.interruptionLevel = UNNotificationInterruptionLevelPassive;
        }
        // The same identifier replaces the one shown: a group that grew.
        UNNotificationRequest* request =
            [UNNotificationRequest requestWithIdentifier:n.key.toNSString()
                                                 content:content
                                                 trigger:nil];
        [UNUserNotificationCenter.currentNotificationCenter
            addNotificationRequest:request
             withCompletionHandler:nil];
    }

    AlohaNotificationDelegate* delegate_ = nil;
    QList<DesktopNotification> pending_;
    bool authorised_ = false;
    bool denied_ = false;
    bool asking_ = false;
};

std::unique_ptr<NotificationService> createMacNotificationService()
{
    NSBundle* bundle = NSBundle.mainBundle;
    if (bundle.bundleIdentifier.length == 0 || ![bundle.bundlePath hasSuffix:@".app"]) {
        return nullptr;
    }
    return std::make_unique<MacNotificationService>();
}

}  // namespace aloha::platform

@implementation AlohaNotificationDelegate

// The app decided to raise it (it does not raise what is on screen), so it
// is shown even while the app is in front.
- (void)userNotificationCenter:(UNUserNotificationCenter*)center
       willPresentNotification:(UNNotification*)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions))completionHandler
{
    Q_UNUSED(center)
    Q_UNUSED(notification)
    completionHandler(UNNotificationPresentationOptionBanner
                      | UNNotificationPresentationOptionList);
}

- (void)userNotificationCenter:(UNUserNotificationCenter*)center
    didReceiveNotificationResponse:(UNNotificationResponse*)response
             withCompletionHandler:(void (^)(void))completionHandler
{
    Q_UNUSED(center)
    NSString* target = response.notification.request.content.userInfo[@"target"];
    const QString value = target != nil ? QString::fromNSString(target) : QString();
    dispatch_async(dispatch_get_main_queue(), ^{
        if (self.owner != nullptr && !value.isEmpty()) {
            self.owner->emitActivated(value);
        }
    });
    completionHandler();
}

@end
