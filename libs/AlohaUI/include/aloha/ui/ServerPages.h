// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// What the pages for Nextcloud Social's own features ask the server for: one
// method for each thing a page does, answered with an ApiCall. The routes and
// who may call them are declared in SocialEndpoints; here is only what a page
// needs beyond that — an answer in the shape it draws, and the knowledge of
// which account it was asked for. A page that knows a path or a field name by
// itself is how these pages came to show nothing.

#include "aloha/network/ApiClient.h"
#include "aloha/ui/ApiCall.h"

#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

#include <functional>

namespace aloha::ui {

class AccountMoving;
class ForYou;

class ServerPages : public QObject {
    Q_OBJECT
    /// The account's server is a Nextcloud Social. Elsewhere none of these
    /// pages is offered.
    Q_PROPERTY(bool available READ available NOTIFY accountChanged)
    /// What shapes the "For you" feed.
    Q_PROPERTY(aloha::ui::ForYou* forYou READ forYou CONSTANT)
    /// Imports from elsewhere.
    Q_PROPERTY(aloha::ui::AccountMoving* moving READ moving CONSTANT)

public:
    explicit ServerPages(QObject* parent = nullptr);

    /// Null where there is no Nextcloud Social account. Answers still on
    /// their way belong to the account before and are dropped.
    void setAccount(network::ApiClient* client, const QString& accountId, const QString& username);
    [[nodiscard]] bool available() const { return client_ != nullptr; }
    [[nodiscard]] ForYou* forYou() const { return forYou_; }
    [[nodiscard]] AccountMoving* moving() const { return moving_; }

    /// Brings up a page by name, from a menu, the palette or another page:
    /// "statistics", "year", "week", "delivery", … (ServerPagesHost.qml).
    Q_INVOKABLE void open(const QString& page, const QVariantMap& about = {});

    // -- For you -------------------------------------------------------------------
    /// {settings, interests: [{tag, score, …}], candidates, thin, cap}
    Q_INVOKABLE QObject* interests();
    Q_INVOKABLE QObject* setInterestSettings(const QVariantMap& changes);
    Q_INVOKABLE QObject* resetInterests();

    // -- Bluesky -------------------------------------------------------------------
    Q_INVOKABLE QObject* blueskyIdentity();
    Q_INVOKABLE QObject* setBlueskyActive(bool active);
    Q_INVOKABLE QObject* setBlueskyPublishBlocks(bool publish);
    Q_INVOKABLE QObject* setBlueskyHandle(const QString& handle, const QString& password);
    Q_INVOKABLE QObject* removeBlueskyHandle();
    Q_INVOKABLE QObject* blueskyFollowFrom(const QString& account);
    Q_INVOKABLE QObject* blueskyFeeds();
    Q_INVOKABLE QObject* blueskySuggestedFeeds();
    Q_INVOKABLE QObject* saveBlueskyFeed(const QString& uri);
    Q_INVOKABLE QObject* removeBlueskyFeed(const QString& uri);
    Q_INVOKABLE QObject* blueskyTrends();
    Q_INVOKABLE QObject* blueskySuggestions();
    Q_INVOKABLE void openBlueskyFeed(const QString& uri, const QString& title);

    // -- Discover -----------------------------------------------------------------------
    Q_INVOKABLE QObject* popularMedia(const QString& kind, int offset);
    Q_INVOKABLE QObject* starterPacks();
    Q_INVOKABLE QObject* starterPack(const QString& slug);
    /// Answers with the handles now followed.
    Q_INVOKABLE QObject* followStarterPack(const QString& slug);

    // -- The top of one's profile -------------------------------------------------------
    Q_INVOKABLE QObject* featuredTags();
    Q_INVOKABLE QObject* featureTag(const QString& name);
    Q_INVOKABLE QObject* unfeatureTag(const QString& id);
    Q_INVOKABLE QObject* featuredTagSuggestions();
    /// The hashtag someone typed as the server keeps it; empty for what is none.
    Q_INVOKABLE static QString hashtagIn(const QString& typed);

    // -- Collections --------------------------------------------------------------------
    Q_INVOKABLE QObject* collectionsOf(const QString& accountId);
    Q_INVOKABLE void openCollection(const QString& id, const QString& title, const QString& description);

    // -- Video --------------------------------------------------------------------------
    /// What a watch page says about a post's video; see VideoDetails.h. On any server.
    Q_INVOKABLE QObject* videoDetails(const QString& statusId);

    // -- About one post -----------------------------------------------------------------
    /// The public posts made at a place: {id, name, country}.
    Q_INVOKABLE void openPlace(const QVariantMap& place);
    /// Names the people in one of the person's own pictures: the whole list,
    /// so whoever is left out is taken off. Answers with those the server
    /// found.
    Q_INVOKABLE QObject* tagPeople(const QString& statusId, const QStringList& accounts);
    /// Takes the person's own name off somebody's picture; `others` stay.
    Q_INVOKABLE void takeMyNameOff(const QString& statusId, const QVariantList& others);
    /// Puts a reply in the person's own conversation away for everybody, or
    /// shows it again. At once here, and back if the server refuses.
    Q_INVOKABLE void setReplyHidden(const QString& statusId, bool hidden);
    /// Who may reply to (field "reply_policy") or quote
    /// ("quote_approval_policy") the person's own post from now on.
    Q_INVOKABLE void setInteractionPolicy(const QString& statusId, const QString& field, const QString& value);

    // -- Held posts, calendar ----------------------------------------------------------
    /// The posts waiting, each with the server's own words for why.
    Q_INVOKABLE QObject* heldPosts();
    Q_INVOKABLE QObject* withdrawHeldPost(const QString& id);
    /// An event into the person's Nextcloud calendar; says what came of it.
    Q_INVOKABLE void importEvent(const QString& statusId);

    // -- Switches ------------------------------------------------------------------------
    Q_INVOKABLE QObject* aiContent();
    Q_INVOKABLE QObject* setHideAiContent(bool hide);
    Q_INVOKABLE QObject* filesComments();
    Q_INVOKABLE QObject* setFilesComments(bool enabled);
    Q_INVOKABLE QObject* directMessages();
    Q_INVOKABLE QObject* setDirectMessages(const QString& from);
    Q_INVOKABLE QObject* notificationDelivery();
    Q_INVOKABLE QObject* setNotificationDelivery(const QVariantMap& changes);

    /// Whom the notification policy always lets through.
    Q_INVOKABLE QObject* allowedSenders();
    Q_INVOKABLE QObject* stopAllowing(const QString& accountId);

    // -- Apps, channels --------------------------------------------------------------------
    Q_INVOKABLE QObject* authorizedApps();
    Q_INVOKABLE QObject* revokeApp(const QString& id);
    Q_INVOKABLE QObject* channels();
    Q_INVOKABLE QObject* createChannel(const QString& handle, const QString& name, const QString& description);
    Q_INVOKABLE QObject* updateChannel(const QString& id, const QString& name, const QString& description);

    // -- Your data out ------------------------------------------------------------------------
    /// Asks the server to put the archive together: `{direct: true}` when it is
    /// small enough to wait for (then exportAccount()), otherwise it is written
    /// into the person's Files, `{direct: false, folder}`.
    Q_INVOKABLE QObject* startExport();
    Q_INVOKABLE QObject* exportAccount(const QUrl& file);
    Q_INVOKABLE QObject* exportList(const QString& kind, const QUrl& file);
    /// "aloha-social-alice-2026-12-22.zip", in the folder downloads go to.
    Q_INVOKABLE [[nodiscard]] QUrl suggestedFile(const QString& what, const QString& suffix) const;

    // -- Looking back ----------------------------------------------------------------------------
    Q_INVOKABLE QObject* delivery(const QString& statusId);
    Q_INVOKABLE QObject* statistics(int days, bool fresh = false);
    Q_INVOKABLE QObject* exportStatistics(int days, const QUrl& file);
    /// The reports, newest year first, each with the posts it names in place
    /// of their ids: [{year, archetype, months, posts, followers, hashtags,
    /// best: [{kind, status, excerpt}]}].
    Q_INVOKABLE QObject* annualReports();
    Q_INVOKABLE void markAnnualReportRead(int year);
    Q_INVOKABLE QObject* onThisDay();
    Q_INVOKABLE QObject* recap();
    Q_INVOKABLE QObject* setRecap(bool enabled);

    /// The beginning of what a post says, without its markup.
    Q_INVOKABLE static QString excerpt(const QVariantMap& status);

    // Shapes, on their own for the tests.
    [[nodiscard]] static QVariant shapeHeld(const QVariant& answer);
    [[nodiscard]] static QVariant shapeAnnualReports(const QVariant& answer);
    /// `{key: [...]}` as the list in it; anything else as an empty one.
    [[nodiscard]] static ApiCall::Shape listUnder(const QString& key);

Q_SIGNALS:
    /// Another account, or none: what the pages show is no longer true.
    void accountChanged();
    void openRequested(const QString& page, const QVariantMap& about);
    /// A list of posts behind a route, for the saved-feed pane.
    void feedRequested(const aloha::network::Endpoint& endpoint, const QString& title, const QString& subtitle);
    void message(const QString& text);
    /// What Nextcloud Social says of a post has changed; every list showing
    /// it follows. A null value takes the key out (Status::social).
    /// The signed-in person's profile shows something else now.
    void ownProfileChanged();
    /// The account with this local id is gone from its server.
    void accountDeleted(const QString& accountId);
    void postAmended(const QString& statusId, const QJsonObject& social);

private:
    friend class ForYou;
    friend class AccountMoving;
    ApiCall* call(const network::Endpoint& endpoint, ApiCall::Shape shape = {});
    ApiCall* prepared(ApiCall::Prepare prepare, ApiCall::Shape shape = {});
    QObject* download(const network::Endpoint& endpoint, const QUrl& file);
    static ApiCall* forQml(ApiCall* call);
    /// The call, with its answer handed on as postAmended().
    ApiCall* amend(ApiCall* call, const QString& statusId,
                   std::function<QJsonObject(const QVariant& answer)> read);

    network::ApiClient* client_ = nullptr;
    QString accountId_;
    QString username_;
    /// The calls of the account now shown are children of this; it goes, and
    /// they with it, when another account comes.
    QObject* calls_ = nullptr;
    ForYou* forYou_;
    AccountMoving* moving_;
};

}  // namespace aloha::ui
