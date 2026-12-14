// SPDX-License-Identifier: MIT
#include "aloha/ui/ProfileController.h"

#include "aloha/html/Parser.h"
#include "aloha/ui/AvatarIdentity.h"

#include <QJsonArray>
#include <QLocale>
#include <QVariantMap>

namespace aloha::ui {

namespace {
constexpr int kPageSize = 40;
}

ProfileController::ProfileController(QObject* parent) : QObject(parent)
{
    connect(&people_, &AccountListModel::actionFailed, this,
            &ProfileController::actionFailed);
}

void ProfileController::setClient(network::ApiClient* client)
{
    client_ = client;
    people_.setClient(client);
}

void ProfileController::setRepository(store::TimelineRepository* repo,
                                      const QString& cacheAccountId)
{
    repo_ = repo;
    cacheAccountId_ = cacheAccountId;
}

void ProfileController::setSelfAccountId(const QString& id) { selfAccountId_ = id; }

bool ProfileController::isSelf() const
{
    return !selfAccountId_.isEmpty() && selfAccountId_ == account_.id;
}

QString ProfileController::handle() const
{
    return account_.acct.isEmpty() ? QString() : u'@' + account_.acct;
}

QString ProfileController::avatarUrl() const
{
    return account_.avatar ? account_.avatar->toString() : QString();
}

QString ProfileController::headerUrl() const
{
    return account_.header ? account_.header->toString() : QString();
}

QString ProfileController::joinedText() const
{
    if (!account_.createdAt) {
        return {};
    }
    return tr("Joined %1").arg(
        QLocale::system().toString(account_.createdAt->date(), QLocale::LongFormat));
}

QString ProfileController::followButtonText() const
{
    if (relationship_.blocking) {
        return tr("Unblock");
    }
    if (relationship_.requested) {
        // 05 §6 — a request to a locked account is pending, not granted, and
        // the button must not claim otherwise.
        return tr("Requested");
    }
    if (relationship_.following) {
        return tr("Following");
    }
    return account_.locked ? tr("Request to follow") : tr("Follow");
}

void ProfileController::setLoading(bool loading, const QString& error)
{
    loading_ = loading;
    error_ = error;
    Q_EMIT changed();
}

void ProfileController::close()
{
    open_ = false;
    account_ = {};
    relationship_ = {};
    relationshipKnown_ = false;
    noteStyled_.clear();
    fields_.clear();
    nextCursor_.clear();
    tab_ = Posts;
    timeline_.setStatuses({});
    closePeople();
    setLoading(false);
    Q_EMIT relationshipChanged();
    Q_EMIT tabChanged();
}

void ProfileController::openAccount(const QString& accountId)
{
    if (accountId.isEmpty() || client_ == nullptr) {
        return;
    }
    Q_EMIT opened();
    if (open_ && account_.id == accountId) {
        return;   // already here; re-fetching would only blank the view
    }
    open_ = true;
    account_ = {};
    relationship_ = {};
    relationshipKnown_ = false;
    noteStyled_.clear();
    fields_.clear();
    nextCursor_.clear();
    tab_ = Posts;
    timeline_.setStatuses({});
    closePeople();
    setLoading(true);
    Q_EMIT tabChanged();
    Q_EMIT relationshipChanged();

    fetchAccount(accountId);
}

void ProfileController::openHandle(const QString& handle)
{
    if (client_ == nullptr) {
        return;
    }
    QString query = handle;
    while (query.startsWith(u'@')) {
        query.remove(0, 1);
    }
    if (query.isEmpty()) {
        return;
    }
    Q_EMIT opened();
    open_ = true;
    setLoading(true);

    // `resolve` is what makes a handle this server has never seen resolvable
    // at all; without it a remote mention opens an empty profile.
    client_->send(network::Endpoint::misc::search(query, QStringLiteral("accounts"),
                                                  true, 5))
        .then(this, [this, query](const network::Result<network::Response>& r) {
            if (!r) {
                setLoading(false, r.error().serverMessage.isEmpty()
                                      ? r.error().toString()
                                      : r.error().serverMessage);
                return;
            }
            const auto accounts = models::lossyArray<models::Account>(
                r->object().value(u"accounts").toArray());
            // An exact acct match wins over the first result: searching for
            // "karl" must not open "karlsson" because it sorted higher.
            for (const models::Account& account : accounts) {
                if (account.acct.compare(query, Qt::CaseInsensitive) == 0) {
                    applyAccount(account);
                    fetchRelationship();
                    fetchStatuses(true);
                    return;
                }
            }
            if (accounts.isEmpty()) {
                setLoading(false, tr("No account called %1 was found.").arg(query));
                return;
            }
            applyAccount(accounts.first());
            fetchRelationship();
            fetchStatuses(true);
        });
}

void ProfileController::fetchAccount(const QString& accountId)
{
    client_->account(network::Endpoint::accounts::fetch(accountId))
        .then(this, [this](const network::Result<models::Account>& r) {
            if (!r) {
                setLoading(false, r.error().serverMessage.isEmpty()
                                      ? r.error().toString()
                                      : r.error().serverMessage);
                return;
            }
            applyAccount(*r);
            fetchRelationship();
            fetchStatuses(true);
        });
}

void ProfileController::applyAccount(const models::Account& account)
{
    account_ = account;
    // The note is HTML and goes through the same parser as a status body, so
    // a link in a bio behaves like a link in a post.
    noteStyled_ = html::Parser::parse(account_.note).styled;
    // Qualified: the class has readers of the same names, and an
    // unqualified call finds those instead of the free functions.
    initials_ = ui::avatarInitials(account_);
    hue_ = ui::avatarHue(account_);

    fields_.clear();
    for (const models::AccountField& field : account_.fields) {
        fields_.append(QVariantMap{
            {QStringLiteral("name"), field.name},
            {QStringLiteral("value"), html::Parser::parse(field.value).styled},
            // 05 §6 — verified is the server's claim, never ours.
            {QStringLiteral("verified"), field.isVerified()},
        });
    }
    setLoading(false);
}

void ProfileController::fetchRelationship()
{
    if (client_ == nullptr || !client_->hasToken() || account_.id.isEmpty()) {
        return;
    }
    client_->send(network::Endpoint::accounts::relationships({account_.id}))
        .then(this, [this](const network::Result<network::Response>& r) {
            if (!r) {
                return;   // the profile is still readable without it
            }
            const auto relationships =
                models::lossyArray<models::Relationship>(r->array());
            if (relationships.isEmpty()) {
                return;
            }
            relationship_ = relationships.first();
            relationshipKnown_ = true;
            Q_EMIT relationshipChanged();
        });
}

network::Endpoint ProfileController::statusesEndpoint() const
{
    // 05 §6 — three queries, not one list filtered here. Filtering locally
    // means paging through a hundred replies to find twenty posts.
    const bool onlyMedia = tab_ == Media;
    const bool excludeReplies = tab_ == Posts || tab_ == Media;
    return network::Endpoint::accounts::statuses(account_.id, onlyMedia,
                                                 excludeReplies);
}

void ProfileController::setTab(int tab)
{
    const int clamped = std::clamp(tab, static_cast<int>(Posts),
                                   static_cast<int>(Media));
    if (tab_ == clamped) {
        return;
    }
    tab_ = clamped;
    nextCursor_.clear();
    timeline_.setStatuses({});
    Q_EMIT tabChanged();
    fetchStatuses(true);
}

void ProfileController::fetchStatuses(bool atHead)
{
    if (client_ == nullptr || account_.id.isEmpty() || fetching_) {
        return;
    }
    if (!atHead && nextCursor_.isEmpty()) {
        return;
    }
    fetching_ = true;
    setLoading(true);

    auto handle = [this, atHead](
                      const network::Result<network::Paginated<models::Status>>& r) {
        fetching_ = false;
        if (!r) {
            setLoading(false, r.error().serverMessage.isEmpty()
                                  ? r.error().toString()
                                  : r.error().serverMessage);
            return;
        }
        nextCursor_ = r->next.value_or(QUrl{});
        if (atHead) {
            timeline_.setStatuses(r->items);
        } else {
            timeline_.appendStatuses(r->items);
        }
        // A profile's posts are cached like any other timeline, so reopening
        // it offline shows what was there — 01 §6.
        if (repo_ != nullptr && !cacheAccountId_.isEmpty() && !r->items.isEmpty()) {
            repo_->merge(cacheAccountId_,
                         QStringLiteral("account:%1:%2").arg(account_.id)
                             .arg(tab_),
                         r->items, atHead, r->items.size() >= kPageSize);
        }
        setLoading(false);
    };

    if (atHead) {
        network::Endpoint page = statusesEndpoint();
        page.paged(kPageSize);
        client_->statuses(page).then(this, handle);
    } else {
        client_->statuses(nextCursor_).then(this, handle);
    }
}

void ProfileController::loadOlder() { fetchStatuses(false); }

// ---- Actions --------------------------------------------------------------

void ProfileController::toggleFollow()
{
    if (client_ == nullptr || account_.id.isEmpty()) {
        return;
    }
    if (relationship_.blocking) {
        // The button reads Unblock in this state, so that is what it does.
        toggleBlock();
        return;
    }
    const bool wasFollowing = relationship_.following || relationship_.requested;
    const models::Relationship before = relationship_;

    if (wasFollowing) {
        relationship_.following = false;
        relationship_.requested = false;
    } else if (account_.locked) {
        relationship_.requested = true;
    } else {
        relationship_.following = true;
    }
    Q_EMIT relationshipChanged();

    const network::Endpoint endpoint =
        wasFollowing ? network::Endpoint::accounts::unfollow(account_.id)
                     : network::Endpoint::accounts::follow(account_.id, true, false);
    client_->send(endpoint).then(
        this, [this, before](const network::Result<network::Response>& r) {
            if (!r) {
                relationship_ = before;
                Q_EMIT relationshipChanged();
                Q_EMIT actionFailed(r.error().serverMessage.isEmpty()
                                        ? r.error().toString()
                                        : r.error().serverMessage);
                return;
            }
            if (auto relationship = models::Relationship::fromJson(r->object())) {
                relationship_ = *relationship;
                relationshipKnown_ = true;
                Q_EMIT relationshipChanged();
            }
        });
}

void ProfileController::toggleBlock()
{
    if (client_ == nullptr || account_.id.isEmpty()) {
        return;
    }
    const bool nowOn = !relationship_.blocking;
    const models::Relationship before = relationship_;
    relationship_.blocking = nowOn;
    if (nowOn) {
        relationship_.following = false;
        relationship_.followedBy = false;
        relationship_.requested = false;
    }
    Q_EMIT relationshipChanged();

    client_->send(network::Endpoint::accounts::block(account_.id, nowOn))
        .then(this, [this, before](const network::Result<network::Response>& r) {
            if (!r) {
                relationship_ = before;
                Q_EMIT relationshipChanged();
                Q_EMIT actionFailed(r.error().serverMessage.isEmpty()
                                        ? r.error().toString()
                                        : r.error().serverMessage);
                return;
            }
            if (auto relationship = models::Relationship::fromJson(r->object())) {
                relationship_ = *relationship;
                Q_EMIT relationshipChanged();
            }
        });
}

void ProfileController::toggleMute()
{
    if (client_ == nullptr || account_.id.isEmpty()) {
        return;
    }
    const bool nowOn = !relationship_.muting;
    const models::Relationship before = relationship_;
    relationship_.muting = nowOn;
    Q_EMIT relationshipChanged();

    const network::Endpoint endpoint =
        nowOn ? network::Endpoint::accounts::mute(account_.id, true, 0)
              : network::Endpoint::accounts::unmute(account_.id);
    client_->send(endpoint).then(
        this, [this, before](const network::Result<network::Response>& r) {
            if (!r) {
                relationship_ = before;
                Q_EMIT relationshipChanged();
                Q_EMIT actionFailed(r.error().serverMessage.isEmpty()
                                        ? r.error().toString()
                                        : r.error().serverMessage);
                return;
            }
            if (auto relationship = models::Relationship::fromJson(r->object())) {
                relationship_ = *relationship;
                Q_EMIT relationshipChanged();
            }
        });
}

// ---- Followers and following ----------------------------------------------

void ProfileController::showFollowers()
{
    if (account_.id.isEmpty()) {
        return;
    }
    peopleTitle_ = tr("Followers of %1").arg(displayName());
    Q_EMIT peopleChanged();
    people_.load(network::Endpoint::accounts::followers(account_.id));
}

void ProfileController::showFollowing()
{
    if (account_.id.isEmpty()) {
        return;
    }
    peopleTitle_ = tr("%1 follows").arg(displayName());
    Q_EMIT peopleChanged();
    people_.load(network::Endpoint::accounts::following(account_.id));
}

void ProfileController::closePeople()
{
    if (peopleTitle_.isEmpty()) {
        return;
    }
    peopleTitle_.clear();
    people_.clear();
    Q_EMIT peopleChanged();
}

}  // namespace aloha::ui
