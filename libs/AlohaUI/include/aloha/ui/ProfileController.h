// SPDX-License-Identifier: MIT
#pragma once

// 05 §6 — a profile is a header, a relationship, and three tabs over the same
// account: Posts, Posts and replies, Media. The tabs are three different
// queries against /api/v1/accounts/{id}/statuses rather than one list
// filtered locally, because filtering locally means paging through replies to
// find twenty posts.

#include "aloha/models/Account.h"
#include "aloha/models/Relationship.h"
#include "aloha/network/ApiClient.h"
#include "aloha/store/TimelineRepository.h"
#include "aloha/ui/AccountListModel.h"
#include "aloha/ui/TimelineModel.h"

#include <QObject>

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

    Q_PROPERTY(bool following READ following NOTIFY relationshipChanged)
    Q_PROPERTY(bool followedBy READ followedBy NOTIFY relationshipChanged)
    Q_PROPERTY(bool requested READ requested NOTIFY relationshipChanged)
    Q_PROPERTY(bool blocking READ blocking NOTIFY relationshipChanged)
    Q_PROPERTY(bool muting READ muting NOTIFY relationshipChanged)
    Q_PROPERTY(bool relationshipKnown READ relationshipKnown NOTIFY relationshipChanged)
    Q_PROPERTY(QString followButtonText READ followButtonText NOTIFY relationshipChanged)

    Q_PROPERTY(TimelineModel* timeline READ timeline CONSTANT)
    Q_PROPERTY(AccountListModel* people READ people CONSTANT)
    Q_PROPERTY(int tab READ tab WRITE setTab NOTIFY tabChanged)
    Q_PROPERTY(QString peopleTitle READ peopleTitle NOTIFY peopleChanged)
    Q_PROPERTY(bool peopleOpen READ peopleOpen NOTIFY peopleChanged)

public:
    /// 05 §6 — the three tabs, in the order they are drawn.
    enum Tab { Posts = 0, PostsAndReplies = 1, Media = 2 };
    Q_ENUM(Tab)

    explicit ProfileController(QObject* parent = nullptr);

    void setClient(network::ApiClient*);
    void setRepository(store::TimelineRepository*, const QString& cacheAccountId);
    /// So the profile knows when it is looking at its own reader.
    void setSelfAccountId(const QString&);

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

    [[nodiscard]] bool following() const { return relationship_.following; }
    [[nodiscard]] bool followedBy() const { return relationship_.followedBy; }
    [[nodiscard]] bool requested() const { return relationship_.requested; }
    [[nodiscard]] bool blocking() const { return relationship_.blocking; }
    [[nodiscard]] bool muting() const { return relationship_.muting; }
    [[nodiscard]] bool relationshipKnown() const { return relationshipKnown_; }
    /// Follow · Requested · Following · Unblock — the button says what it
    /// will do, except while following, where it says the current state and
    /// confirms on click.
    [[nodiscard]] QString followButtonText() const;

    [[nodiscard]] TimelineModel* timeline() { return &timeline_; }
    [[nodiscard]] AccountListModel* people() { return &people_; }
    [[nodiscard]] int tab() const { return tab_; }
    void setTab(int);
    [[nodiscard]] QString peopleTitle() const { return peopleTitle_; }
    [[nodiscard]] bool peopleOpen() const { return !peopleTitle_.isEmpty(); }

    Q_INVOKABLE void openAccount(const QString& accountId);
    /// Opening by handle is what a mention link routes to: the id is not in
    /// the href and resolving it needs a search.
    Q_INVOKABLE void openHandle(const QString& handle);
    Q_INVOKABLE void close();
    Q_INVOKABLE void loadOlder();

    Q_INVOKABLE void toggleFollow();
    Q_INVOKABLE void toggleBlock();
    Q_INVOKABLE void toggleMute();

    Q_INVOKABLE void showFollowers();
    Q_INVOKABLE void showFollowing();
    Q_INVOKABLE void closePeople();

Q_SIGNALS:
    void changed();
    /// A profile was asked for, even the one already showing: the shell
    /// brings the profile to the front of the detail column.
    void opened();
    void relationshipChanged();
    void tabChanged();
    void peopleChanged();
    void actionFailed(const QString& reason);
    /// The profile cannot open a composer itself; the shell does.
    void mentionRequested(const QString& handle);

private:
    void setLoading(bool, const QString& error = {});
    void fetchAccount(const QString& accountId);
    void fetchRelationship();
    void fetchStatuses(bool atHead);
    [[nodiscard]] network::Endpoint statusesEndpoint() const;
    void applyAccount(const models::Account&);

    network::ApiClient* client_ = nullptr;
    store::TimelineRepository* repo_ = nullptr;
    QString cacheAccountId_;
    QString selfAccountId_;

    models::Account account_;
    models::Relationship relationship_;
    QString noteStyled_;
    QString initials_;
    QVariantList fields_;
    QUrl nextCursor_;
    TimelineModel timeline_;
    AccountListModel people_;
    QString peopleTitle_;
    QString error_;
    int  hue_ = 0;
    int  tab_ = Posts;
    bool open_ = false;
    bool loading_ = false;
    bool relationshipKnown_ = false;
    bool fetching_ = false;
};

}  // namespace aloha::ui
