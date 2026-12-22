// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §6 — a profile is a header, a relationship, and tabs over the same
// account. Each tab is its own query against the server rather than one list
// filtered here, because filtering locally means paging through replies to
// find twenty posts.
//
// G61 — the web app's tabs: Posts (with a Boosts switch and a featured
// hashtag filter), Photos, Videos and, on Nextcloud Social, Tagged; the
// reader's own profile adds Saved (Favourites / Bookmarks). Collections,
// Drafts and Statistics wait for G77, G47 and G62.
// G59 — pinned posts on top of Posts, featured hashtags, "Followed by …",
// a moved account's notice, the reader's private note, the people the
// reader features.
// G60 — the relationship menu: boosts, notifications, featuring, the
// private note, removing a follower, muting and blocking (the person or
// their server).

#include "aloha/models/Account.h"
#include "aloha/models/Relationship.h"
#include "aloha/models/ServerCapabilities.h"
#include "aloha/network/ApiClient.h"
#include "aloha/store/TimelineRepository.h"
#include "aloha/ui/AccountListModel.h"
#include "aloha/ui/TimelineModel.h"

#include <QObject>

#include <functional>

namespace aloha::ui {

class ProfileController : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool open READ open NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

    Q_PROPERTY(QString accountId READ accountId NOTIFY changed)
    Q_PROPERTY(QString displayName READ displayName NOTIFY changed)
    Q_PROPERTY(QString handle READ handle NOTIFY changed)
    Q_PROPERTY(QString noteStyled READ noteStyled NOTIFY changed)
    Q_PROPERTY(QString avatarUrl READ avatarUrl NOTIFY changed)
    Q_PROPERTY(QString headerUrl READ headerUrl NOTIFY changed)
    Q_PROPERTY(QString avatarInitials READ avatarInitials NOTIFY changed)
    Q_PROPERTY(int avatarHue READ avatarHue NOTIFY changed)
    Q_PROPERTY(int followersCount READ followersCount NOTIFY changed)
    Q_PROPERTY(int followingCount READ followingCount NOTIFY changed)
    Q_PROPERTY(int statusesCount READ statusesCount NOTIFY changed)
    Q_PROPERTY(QString joinedText READ joinedText NOTIFY changed)
    Q_PROPERTY(bool locked READ locked NOTIFY changed)
    Q_PROPERTY(bool bot READ bot NOTIFY changed)
    Q_PROPERTY(bool isSelf READ isSelf NOTIFY changed)
    /// 05 §6 — the verifiable-link table. A row is "verified" only when the
    /// server says so; the app never checks a rel=me itself and must never
    /// imply it did.
    Q_PROPERTY(QVariantList fields READ fields NOTIFY changed)
    /// The account's public page.
    Q_PROPERTY(QString profileUrl READ profileUrl NOTIFY changed)
    /// The account's server when it is not the reader's: "Block <host>".
    Q_PROPERTY(QString remoteHost READ remoteHost NOTIFY changed)
    /// G59 — "This account has moved to @…": where to.
    Q_PROPERTY(QString movedHandle READ movedHandle NOTIFY changed)
    Q_PROPERTY(QString movedAccountId READ movedAccountId NOTIFY changed)
    /// G59 — the hashtags the account features.
    Q_PROPERTY(QStringList featuredTags READ featuredTags NOTIFY extrasChanged)
    /// G59 — "Followed by Bob, Carol and 3 others you follow", or empty.
    Q_PROPERTY(QString familiarText READ familiarText NOTIFY extrasChanged)
    /// Up to three of them: [{initials, hue, avatarUrl}].
    Q_PROPERTY(QVariantList familiarFaces READ familiarFaces NOTIFY extrasChanged)
    /// G59 — on the reader's own profile, the people they feature:
    /// [{accountId, name, initials, hue, avatarUrl}].
    Q_PROPERTY(QVariantList endorsed READ endorsed NOTIFY extrasChanged)

    Q_PROPERTY(bool following READ following NOTIFY relationshipChanged)
    Q_PROPERTY(bool followedBy READ followedBy NOTIFY relationshipChanged)
    Q_PROPERTY(bool requested READ requested NOTIFY relationshipChanged)
    Q_PROPERTY(bool blocking READ blocking NOTIFY relationshipChanged)
    Q_PROPERTY(bool muting READ muting NOTIFY relationshipChanged)
    Q_PROPERTY(bool showingReblogs READ showingReblogs NOTIFY relationshipChanged)
    Q_PROPERTY(bool notifying READ notifying NOTIFY relationshipChanged)
    Q_PROPERTY(bool endorsedByMe READ endorsedByMe NOTIFY relationshipChanged)
    Q_PROPERTY(bool domainBlocking READ domainBlocking NOTIFY relationshipChanged)
    /// G59/G60 — the reader's private note about them.
    Q_PROPERTY(QString note READ note NOTIFY relationshipChanged)
    Q_PROPERTY(bool relationshipKnown READ relationshipKnown NOTIFY relationshipChanged)
    Q_PROPERTY(QString followButtonText READ followButtonText NOTIFY relationshipChanged)

    Q_PROPERTY(TimelineModel* timeline READ timeline CONSTANT)
    Q_PROPERTY(AccountListModel* people READ people CONSTANT)
    Q_PROPERTY(int tab READ tab WRITE setTab NOTIFY tabChanged)
    /// G61 — the tabs this profile has, in order: [{value, key, title}].
    Q_PROPERTY(QVariantList tabs READ tabs NOTIFY changed)
    /// Posts: boosts shown (Apple's "Boosts" switch).
    Q_PROPERTY(bool showBoosts READ showBoosts WRITE setShowBoosts NOTIFY tabChanged)
    /// Posts: only those carrying this featured hashtag, or empty.
    Q_PROPERTY(QString tagFilter READ tagFilter WRITE setTagFilter NOTIFY tabChanged)
    /// Saved: "favourites" or "bookmarks".
    Q_PROPERTY(QString savedKind READ savedKind WRITE setSavedKind NOTIFY tabChanged)
    Q_PROPERTY(QString peopleTitle READ peopleTitle NOTIFY peopleChanged)
    Q_PROPERTY(bool peopleOpen READ peopleOpen NOTIFY peopleChanged)

public:
    /// G61 — every tab there is; `tabs` lists the ones this profile has.
    /// Drafts (G57) is local: drafts, the outbox and scheduled posts.
    enum Tab { Posts = 0, Photos = 1, Videos = 2, Tagged = 3, Saved = 4, Drafts = 5 };
    Q_ENUM(Tab)

    explicit ProfileController(QObject* parent = nullptr);

    void setClient(network::ApiClient*);
    void setRepository(store::TimelineRepository*, const QString& cacheAccountId);
    /// So the profile knows when it is looking at its own reader.
    void setSelfAccountId(const QString&);
    /// Tagged is Nextcloud Social's; a guest has no relationship to show.
    void setCapabilities(const models::ServerCapabilities&, bool signedIn);
    /// The reader's own server, so "Block <host>" is offered only for others.
    void setHomeHost(const QString&);

    [[nodiscard]] bool open() const { return open_; }
    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] QString error() const { return error_; }

    [[nodiscard]] QString accountId() const { return account_.id; }
    [[nodiscard]] QString displayName() const { return account_.bestName(); }
    [[nodiscard]] QString handle() const;
    [[nodiscard]] QString noteStyled() const { return noteStyled_; }
    [[nodiscard]] QString avatarUrl() const;
    [[nodiscard]] QString headerUrl() const;
    [[nodiscard]] QString avatarInitials() const { return initials_; }
    [[nodiscard]] int avatarHue() const { return hue_; }
    [[nodiscard]] int followersCount() const { return account_.followersCount; }
    [[nodiscard]] int followingCount() const { return account_.followingCount; }
    [[nodiscard]] int statusesCount() const { return account_.statusesCount; }
    [[nodiscard]] QString joinedText() const;
    [[nodiscard]] bool locked() const { return account_.locked; }
    [[nodiscard]] bool bot() const { return account_.bot; }
    [[nodiscard]] bool isSelf() const;
    [[nodiscard]] QVariantList fields() const { return fields_; }
    [[nodiscard]] QString profileUrl() const { return account_.url.toString(); }
    [[nodiscard]] QString remoteHost() const;
    [[nodiscard]] QString movedHandle() const { return movedHandle_; }
    [[nodiscard]] QString movedAccountId() const { return movedAccountId_; }
    [[nodiscard]] QStringList featuredTags() const { return featuredTags_; }
    [[nodiscard]] QString familiarText() const;
    [[nodiscard]] QVariantList familiarFaces() const;
    [[nodiscard]] QVariantList endorsed() const { return endorsed_; }

    [[nodiscard]] bool following() const { return relationship_.following; }
    [[nodiscard]] bool followedBy() const { return relationship_.followedBy; }
    [[nodiscard]] bool requested() const { return relationship_.requested; }
    [[nodiscard]] bool blocking() const { return relationship_.blocking; }
    [[nodiscard]] bool muting() const { return relationship_.muting; }
    [[nodiscard]] bool showingReblogs() const { return relationship_.showingReblogs; }
    [[nodiscard]] bool notifying() const { return relationship_.notifying; }
    [[nodiscard]] bool endorsedByMe() const { return relationship_.endorsed; }
    [[nodiscard]] bool domainBlocking() const { return relationship_.domainBlocking; }
    [[nodiscard]] QString note() const { return relationship_.note; }
    [[nodiscard]] bool relationshipKnown() const { return relationshipKnown_; }
    /// Follow · Requested · Following · Unblock — the button says what it
    /// will do, except while following, where it says the current state and
    /// confirms on click.
    [[nodiscard]] QString followButtonText() const;

    [[nodiscard]] TimelineModel* timeline() { return &timeline_; }
    [[nodiscard]] AccountListModel* people() { return &people_; }
    [[nodiscard]] int tab() const { return tab_; }
    void setTab(int);
    [[nodiscard]] QVariantList tabs() const;
    [[nodiscard]] bool showBoosts() const { return showBoosts_; }
    void setShowBoosts(bool);
    [[nodiscard]] QString tagFilter() const { return tagFilter_; }
    void setTagFilter(const QString&);
    [[nodiscard]] QString savedKind() const { return savedKind_; }
    void setSavedKind(const QString&);
    [[nodiscard]] QString peopleTitle() const { return peopleTitle_; }
    [[nodiscard]] bool peopleOpen() const { return !peopleTitle_.isEmpty(); }

    /// The endpoint the tab on screen reads.
    [[nodiscard]] network::Endpoint statusesEndpoint() const;

    Q_INVOKABLE void openAccount(const QString& accountId);
    /// Opening by handle is what a mention link routes to: the id is not in
    /// the href and resolving it needs a search.
    Q_INVOKABLE void openHandle(const QString& handle);
    /// The account read again, keeping the tab — after an edit of the
    /// reader's own profile.
    Q_INVOKABLE void reload();
    Q_INVOKABLE void close();
    Q_INVOKABLE void loadOlder();

    Q_INVOKABLE void toggleFollow();
    Q_INVOKABLE void toggleBlock();
    Q_INVOKABLE void toggleMute();
    /// G60 — "Hide their boosts" / "Show their boosts" in My Feed. The
    /// server enforces it (POST …/follow with reblogs).
    Q_INVOKABLE void toggleShowBoosts();
    /// G60 — "Notify me when they post".
    Q_INVOKABLE void toggleNotify();
    /// G60 — "Feature on my profile".
    Q_INVOKABLE void toggleEndorse();
    /// G60 — the private note; empty removes it.
    Q_INVOKABLE void setNote(const QString& text);
    /// G60 — they stop following the reader; they are not told.
    Q_INVOKABLE void removeFromFollowers();
    /// G60 — hides everyone on their server. Asked first by the shell.
    Q_INVOKABLE void blockDomain();
    /// The answer to a block or a mute made elsewhere (the session's).
    void applyRelationship(const QJsonObject&);

    Q_INVOKABLE void showFollowers();
    Q_INVOKABLE void showFollowing();
    Q_INVOKABLE void closePeople();

Q_SIGNALS:
    void changed();
    /// A profile was asked for, even the one already showing: the shell
    /// brings the profile to the front of the detail column.
    void opened();
    void relationshipChanged();
    void extrasChanged();
    void tabChanged();
    void peopleChanged();
    void actionFailed(const QString& reason);
    /// A change the person made, confirmed: said in a toast.
    void actionDone(const QString& message);
    /// The profile cannot open a composer itself; the shell does.
    void mentionRequested(const QString& handle);

private:
    void setLoading(bool, const QString& error = {});
    void fetchAccount(const QString& accountId);
    void fetchRelationship();
    void fetchExtras();
    void fetchStatuses(bool atHead);
    void applyAccount(const models::Account&, const QJsonObject& raw);
    void showCached(const QString& accountId);
    /// Resets everything about the account shown, for another one.
    void resetAccount();
    /// Sends a relationship change optimistically: `change` is applied at
    /// once, put back if the server refuses, replaced by its answer if not.
    void changeRelationship(const network::Endpoint&,
                            const std::function<void(models::Relationship&)>& change,
                            const QString& doneMessage = {});
    [[nodiscard]] QString cacheKey() const;
    [[nodiscard]] static QString failure(const network::ApiError&);

    network::ApiClient* client_ = nullptr;
    store::TimelineRepository* repo_ = nullptr;
    QString cacheAccountId_;
    QString selfAccountId_;
    QString homeHost_;
    models::ServerCapabilities capabilities_;
    bool signedIn_ = false;

    models::Account account_;
    models::Relationship relationship_;
    QString wanted_;   ///< the id or @handle it was opened for
    QString noteStyled_;
    QString initials_;
    QVariantList fields_;
    QString movedHandle_;
    QString movedAccountId_;
    QStringList featuredTags_;
    QList<models::Account> familiar_;
    QVariantList endorsed_;
    QUrl nextCursor_;
    TimelineModel timeline_;
    AccountListModel people_;
    QString peopleTitle_;
    QString error_;
    int  hue_ = 0;
    int  tab_ = Posts;
    bool showBoosts_ = true;
    QString tagFilter_;
    QString savedKind_ = QStringLiteral("favourites");
    bool open_ = false;
    bool loading_ = false;
    bool relationshipKnown_ = false;
    bool fetching_ = false;
    /// Bumped whenever the account or the tab changes: an answer for the
    /// previous one is dropped rather than shown here.
    int generation_ = 0;
};

}  // namespace aloha::ui
