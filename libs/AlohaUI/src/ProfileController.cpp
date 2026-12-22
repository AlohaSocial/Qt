// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ProfileController.h"

#include "aloha/html/Parser.h"
#include "aloha/ui/AvatarIdentity.h"

#include <QJsonArray>
#include <QLocale>
#include <QVariantMap>

namespace aloha::ui {

namespace {
constexpr int kPageSize = 40;

QVariantMap face(const models::Account& a)
{
    return QVariantMap{
        {QStringLiteral("accountId"), a.id},
        {QStringLiteral("name"), a.bestName()},
        {QStringLiteral("initials"), avatarInitials(a)},
        {QStringLiteral("hue"), avatarHue(a)},
        {QStringLiteral("avatarUrl"), a.avatar ? a.avatar->toString() : QString()},
    };
}
}  // namespace

ProfileController::ProfileController(QObject* parent) : QObject(parent)
{
    timeline_.setFilterContext(models::FilterContext::Profile);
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

void ProfileController::setCapabilities(const models::ServerCapabilities& caps, bool signedIn)
{
    capabilities_ = caps;
    signedIn_ = signedIn;
}

void ProfileController::setHomeHost(const QString& host) { homeHost_ = host; }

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

QString ProfileController::remoteHost() const
{
    if (!account_.isRemote()) {
        return {};
    }
    const QString host = account_.acct.section(u'@', 1);
    return host.compare(homeHost_, Qt::CaseInsensitive) == 0 ? QString() : host;
}

QString ProfileController::joinedText() const
{
    if (!account_.createdAt) {
        return {};
    }
    // The web app's words.
    return tr("Here since %1").arg(
        QLocale().toString(account_.createdAt->date(), QLocale::LongFormat));
}

QString ProfileController::familiarText() const
{
    if (familiar_.isEmpty()) {
        return {};
    }
    QStringList names;
    for (const models::Account& a : familiar_.mid(0, 2)) {
        names.append(a.bestName());
    }
    const int rest = static_cast<int>(familiar_.size()) - static_cast<int>(names.size());
    if (rest > 0) {
        return tr("Followed by %1 and %n other(s) you follow", nullptr, rest)
            .arg(names.join(QStringLiteral(", ")));
    }
    if (names.size() == 2) {
        return tr("Followed by %1 and %2, who you follow").arg(names.at(0), names.at(1));
    }
    return tr("Followed by %1, who you follow").arg(names.first());
}

QVariantList ProfileController::familiarFaces() const
{
    QVariantList out;
    for (const models::Account& a : familiar_.mid(0, 3)) {
        out.append(face(a));
    }
    return out;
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

QVariantList ProfileController::tabs() const
{
    const auto tab = [](Tab value, const QString& key, const QString& title) {
        return QVariantMap{{QStringLiteral("value"), static_cast<int>(value)},
                           {QStringLiteral("key"), key},
                           {QStringLiteral("title"), title}};
    };
    // The web app's set. Collections waits for G77; the reader's own
    // Drafts and Statistics for G47 and G62.
    QVariantList out{tab(Posts, QStringLiteral("posts"), tr("Posts")),
                     tab(Photos, QStringLiteral("photos"), tr("Photos")),
                     tab(Videos, QStringLiteral("videos"), tr("Videos"))};
    if (capabilities_.isNextcloudSocial()) {
        out.append(tab(Tagged, QStringLiteral("tagged"), tr("Tagged")));
    }
    if (isSelf()) {
        out.append(tab(Saved, QStringLiteral("saved"), tr("Saved")));
        out.append(tab(Drafts, QStringLiteral("drafts"), tr("Drafts")));
    }
    return out;
}

QString ProfileController::failure(const network::ApiError& error)
{
    return error.serverMessage.isEmpty() ? error.toString() : error.serverMessage;
}

void ProfileController::setLoading(bool loading, const QString& error)
{
    loading_ = loading;
    error_ = error;
    Q_EMIT changed();
}

void ProfileController::resetAccount()
{
    ++generation_;
    account_ = {};
    relationship_ = {};
    relationshipKnown_ = false;
    noteStyled_.clear();
    fields_.clear();
    movedHandle_.clear();
    movedAccountId_.clear();
    featuredTags_.clear();
    familiar_.clear();
    endorsed_.clear();
    nextCursor_.clear();
    tab_ = Posts;
    showBoosts_ = true;
    tagFilter_.clear();
    savedKind_ = QStringLiteral("favourites");
    fetching_ = false;
    timeline_.setStatuses({});
    closePeople();
    Q_EMIT extrasChanged();
    Q_EMIT relationshipChanged();
    Q_EMIT tabChanged();
}

void ProfileController::close()
{
    open_ = false;
    resetAccount();
    setLoading(false);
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
    resetAccount();
    wanted_ = accountId;
    setLoading(true);
    fetchAccount(accountId);
}

void ProfileController::reload()
{
    if (!open_ || client_ == nullptr) {
        return;
    }
    if (account_.id.isEmpty()) {
        // It never came: ask again for whom it was opened.
        if (wanted_.startsWith(u'@')) {
            openHandle(wanted_);
        } else {
            openAccount(wanted_);
        }
        return;
    }
    const int tab = tab_;
    const QString id = account_.id;
    ++generation_;
    fetching_ = false;
    tab_ = tab;
    fetchAccount(id);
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
    resetAccount();
    wanted_ = u'@' + query;
    setLoading(true);
    const int generation = generation_;

    // `resolve` is what makes a handle this server has never seen resolvable
    // at all; without it a remote mention opens an empty profile.
    client_->send(network::Endpoint::misc::search(query, QStringLiteral("accounts"),
                                                  true, 5))
        .then(this, [this, query, generation](const network::Result<network::Response>& r) {
            if (generation != generation_) {
                return;
            }
            if (!r) {
                setLoading(false, failure(r.error()));
                return;
            }
            const QJsonArray found = r->object().value(u"accounts").toArray();
            // An exact acct match wins over the first result: searching for
            // "karl" must not open "karlsson" because it sorted higher.
            QJsonObject chosen;
            for (const QJsonValue& v : found) {
                if (v.toObject().value(u"acct").toString().compare(query, Qt::CaseInsensitive)
                    == 0) {
                    chosen = v.toObject();
                    break;
                }
            }
            if (chosen.isEmpty() && !found.isEmpty()) {
                chosen = found.first().toObject();
            }
            const auto account = models::Account::fromJson(chosen);
            if (!account) {
                setLoading(false, tr("No account called %1 was found.").arg(query));
                return;
            }
            applyAccount(*account, chosen);
            fetchRelationship();
            fetchExtras();
            fetchStatuses(true);
        });
}

void ProfileController::fetchAccount(const QString& accountId)
{
    const int generation = generation_;
    client_->send(network::Endpoint::accounts::fetch(accountId))
        .then(this, [this, generation, accountId](const network::Result<network::Response>& r) {
            if (generation != generation_) {
                return;
            }
            if (!r) {
                if (r.error().kind == network::ApiError::Kind::Transport) {
                    showCached(accountId);
                }
                setLoading(false, failure(r.error()));
                return;
            }
            const QJsonObject raw = r->object();
            const auto account = models::Account::fromJson(raw);
            if (!account) {
                setLoading(false, tr("Couldn't load this profile"));
                return;
            }
            applyAccount(*account, raw);
            fetchRelationship();
            fetchExtras();
            fetchStatuses(true);
        });
}

void ProfileController::showCached(const QString& accountId)
{
    // 01 §6 — without a network, the person as their last post here has
    // them, over the posts seen on an earlier visit.
    if (repo_ == nullptr || cacheAccountId_.isEmpty()) {
        return;
    }
    if (account_.id != accountId) {
        const QString visited = QStringLiteral("account:%1:%2").arg(accountId).arg(int(Posts));
        for (const models::Status& s : repo_->statuses(cacheAccountId_, visited, kPageSize)) {
            if (s.account.id == accountId) {
                applyAccount(s.account, {});
                break;
            }
        }
    }
    if (account_.id == accountId && timeline_.rowCount() == 0) {
        timeline_.setStatuses(repo_->statuses(cacheAccountId_, cacheKey(), 200));
    }
}

void ProfileController::applyAccount(const models::Account& account, const QJsonObject& raw)
{
    account_ = account;
    // The note is HTML and goes through the same parser as a status body, so
    // a link in a bio behaves like a link in a post.
    noteStyled_ = html::Parser::parse(account_.note).styledWithAddresses();
    // Qualified: the class has readers of the same names, and an
    // unqualified call finds those instead of the free functions.
    initials_ = ui::avatarInitials(account_);
    hue_ = ui::avatarHue(account_);

    fields_.clear();
    for (const models::AccountField& field : account_.fields) {
        fields_.append(QVariantMap{
            {QStringLiteral("name"), field.name},
            {QStringLiteral("value"), html::Parser::parse(field.value).styledWithAddresses()},
            // 05 §6 — verified is the server's claim, never ours.
            {QStringLiteral("verified"), field.isVerified()},
        });
    }
    // G59 — "This account has moved to …".
    movedHandle_.clear();
    movedAccountId_.clear();
    if (const auto moved = models::Account::fromJson(raw.value(u"moved").toObject())) {
        movedHandle_ = u'@' + moved->acct;
        movedAccountId_ = moved->id;
    }
    setLoading(false);
}

void ProfileController::applyRelationship(const QJsonObject& object)
{
    if (auto relationship = models::Relationship::fromJson(object);
        relationship && relationship->id == account_.id) {
        relationship_ = *relationship;
        relationshipKnown_ = true;
        Q_EMIT relationshipChanged();
    }
}

void ProfileController::fetchRelationship()
{
    if (client_ == nullptr || !client_->hasToken() || account_.id.isEmpty() || isSelf()) {
        return;
    }
    const int generation = generation_;
    client_->send(network::Endpoint::accounts::relationships({account_.id}))
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != generation_ || !r) {
                return;   // the profile is still readable without it
            }
            const QJsonArray all = r->array();
            if (!all.isEmpty()) {
                applyRelationship(all.first().toObject());
            }
        });
}

void ProfileController::fetchExtras()
{
    if (client_ == nullptr || account_.id.isEmpty()) {
        return;
    }
    const int generation = generation_;
    // Featured hashtags are public.
    client_->send(network::Endpoint::accounts::featuredTags(account_.id))
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != generation_ || !r) {
                return;
            }
            featuredTags_.clear();
            for (const QJsonValue& v : r->array()) {
                const QString name = v.toObject().value(u"name").toString();
                if (!name.isEmpty()) {
                    featuredTags_.append(name);
                }
            }
            Q_EMIT extrasChanged();
        });
    if (!client_->hasToken()) {
        return;
    }
    if (isSelf()) {
        client_->send(network::Endpoint::accounts::endorsements())
            .then(this, [this, generation](const network::Result<network::Response>& r) {
                if (generation != generation_ || !r) {
                    return;
                }
                endorsed_.clear();
                for (const models::Account& a :
                     models::lossyArray<models::Account>(r->array())) {
                    endorsed_.append(face(a));
                }
                Q_EMIT extrasChanged();
            });
        return;
    }
    client_->send(network::Endpoint::accounts::familiarFollowers({account_.id}))
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != generation_ || !r) {
                return;
            }
            familiar_.clear();
            for (const QJsonValue& v : r->array()) {
                const QJsonObject entry = v.toObject();
                if (models::readId(entry.value(u"id")) == account_.id) {
                    familiar_ = models::lossyArray<models::Account>(
                        entry.value(u"accounts").toArray());
                }
            }
            Q_EMIT extrasChanged();
        });
}

network::Endpoint ProfileController::statusesEndpoint() const
{
    using network::Endpoint;
    network::ProfilePostFilter filter;
    switch (tab_) {
    case Photos:
        filter.mediaType = QStringLiteral("image");
        break;
    case Videos:
        filter.mediaType = QStringLiteral("video");
        break;
    case Tagged:
        return Endpoint::accounts::tagged(account_.id);
    case Saved:
        return savedKind_ == QLatin1String("bookmarks") ? Endpoint::timelines::bookmarks()
                                                        : Endpoint::timelines::favourites();
    case Posts:
    default:
        filter.excludeReblogs = !showBoosts_;
        filter.tagged = tagFilter_;
        break;
    }
    return Endpoint::accounts::statuses(account_.id, filter);
}

QString ProfileController::cacheKey() const
{
    QString key = QStringLiteral("account:%1:%2").arg(account_.id).arg(tab_);
    if (tab_ == Posts && !tagFilter_.isEmpty()) {
        key += QStringLiteral(":#") + tagFilter_;
    }
    if (tab_ == Posts && !showBoosts_) {
        key += QStringLiteral(":own");
    }
    if (tab_ == Saved) {
        key += u':' + savedKind_;
    }
    return key;
}

void ProfileController::setTab(int tab)
{
    const int clamped = std::clamp(tab, static_cast<int>(Posts), static_cast<int>(Drafts));
    if (tab_ == clamped) {
        return;
    }
    tab_ = clamped;
    ++generation_;
    fetching_ = false;
    nextCursor_.clear();
    timeline_.setStatuses({});
    Q_EMIT tabChanged();
    // The Drafts tab is drawn from this computer and the scheduled list,
    // not from a timeline.
    if (tab_ != Drafts) {
        fetchStatuses(true);
    }
}

void ProfileController::setShowBoosts(bool show)
{
    if (showBoosts_ == show) {
        return;
    }
    showBoosts_ = show;
    ++generation_;
    fetching_ = false;
    nextCursor_.clear();
    Q_EMIT tabChanged();
    if (tab_ == Posts) {
        fetchStatuses(true);
    }
}

void ProfileController::setTagFilter(const QString& tag)
{
    QString clean = tag;
    while (clean.startsWith(u'#')) {
        clean.remove(0, 1);
    }
    if (tagFilter_ == clean && tab_ == Posts) {
        return;
    }
    tagFilter_ = clean;
    tab_ = Posts;
    ++generation_;
    fetching_ = false;
    nextCursor_.clear();
    timeline_.setStatuses({});
    Q_EMIT tabChanged();
    fetchStatuses(true);
}

void ProfileController::setSavedKind(const QString& kind)
{
    const QString clean =
        kind == QLatin1String("bookmarks") ? kind : QStringLiteral("favourites");
    if (savedKind_ == clean) {
        return;
    }
    savedKind_ = clean;
    ++generation_;
    fetching_ = false;
    nextCursor_.clear();
    Q_EMIT tabChanged();
    if (tab_ == Saved) {
        timeline_.setStatuses({});
        fetchStatuses(true);
    }
}

void ProfileController::fetchStatuses(bool atHead)
{
    if (tab_ == Drafts) {
        return;
    }
    if (client_ == nullptr || account_.id.isEmpty() || fetching_) {
        return;
    }
    if (!atHead && nextCursor_.isEmpty()) {
        return;
    }
    if (tab_ == Saved && !isSelf()) {
        return;
    }
    fetching_ = true;
    setLoading(true);
    const int generation = generation_;
    const QString key = cacheKey();

    auto publish = [this, atHead, generation, key](
                       const network::Result<network::Paginated<models::Status>>& r,
                       const QList<models::Status>& pinned) {
        if (generation != generation_) {
            return;
        }
        fetching_ = false;
        if (!r) {
            if (r.error().kind == network::ApiError::Kind::Transport) {
                showCached(account_.id);
            }
            setLoading(false, failure(r.error()));
            return;
        }
        nextCursor_ = r->next.value_or(QUrl{});
        if (atHead) {
            // G59 — pinned posts on top of Posts, once, marked as pinned.
            QList<models::Status> rows = pinned;
            QSet<QString> seen;
            for (const models::Status& s : pinned) {
                seen.insert(s.id);
            }
            for (const models::Status& s : r->items) {
                if (!seen.contains(s.id)) {
                    rows.append(s);
                }
            }
            timeline_.setStatuses(rows);
        } else {
            timeline_.appendStatuses(r->items);
        }
        // A profile's posts are cached like any other timeline, so reopening
        // it offline shows what was there — 01 §6.
        if (repo_ != nullptr && !cacheAccountId_.isEmpty() && !r->items.isEmpty()) {
            repo_->merge(cacheAccountId_, key, r->items, atHead,
                         r->items.size() >= kPageSize);
        }
        setLoading(false);
    };

    if (!atHead) {
        client_->statuses(nextCursor_).then(
            this, [publish](const network::Result<network::Paginated<models::Status>>& r) {
                publish(r, {});
            });
        return;
    }
    network::Endpoint page = statusesEndpoint();
    page.paged(kPageSize);
    const bool wantsPinned = tab_ == Posts && tagFilter_.isEmpty();
    if (!wantsPinned) {
        client_->statuses(page).then(
            this, [publish](const network::Result<network::Paginated<models::Status>>& r) {
                publish(r, {});
            });
        return;
    }
    network::ProfilePostFilter pinnedFilter;
    pinnedFilter.pinned = true;
    network::Endpoint pinnedPage = network::Endpoint::accounts::statuses(account_.id, pinnedFilter);
    pinnedPage.paged(5);
    client_->statuses(pinnedPage).then(this, [this, page, publish, generation](
                                                 const network::Result<
                                                     network::Paginated<models::Status>>& p) {
        if (generation != generation_) {
            return;
        }
        QList<models::Status> pinned;
        if (p) {
            for (models::Status s : p->items) {
                s.pinned = true;
                pinned.append(std::move(s));
            }
        }
        client_->statuses(page).then(
            this, [publish, pinned](const network::Result<network::Paginated<models::Status>>& r) {
                publish(r, pinned);
            });
    });
}

void ProfileController::loadOlder() { fetchStatuses(false); }

// ---- Actions --------------------------------------------------------------

void ProfileController::changeRelationship(
    const network::Endpoint& endpoint, const std::function<void(models::Relationship&)>& change,
    const QString& doneMessage)
{
    if (client_ == nullptr || account_.id.isEmpty()) {
        return;
    }
    const models::Relationship before = relationship_;
    change(relationship_);
    Q_EMIT relationshipChanged();
    const QString id = account_.id;
    client_->send(endpoint).then(
        this, [this, before, id, doneMessage](const network::Result<network::Response>& r) {
            if (account_.id != id) {
                return;
            }
            if (!r) {
                relationship_ = before;
                Q_EMIT relationshipChanged();
                Q_EMIT actionFailed(failure(r.error()));
                return;
            }
            applyRelationship(r->object());
            if (!doneMessage.isEmpty()) {
                Q_EMIT actionDone(doneMessage);
            }
        });
}

void ProfileController::toggleFollow()
{
    if (relationship_.blocking) {
        // The button reads Unblock in this state, so that is what it does.
        toggleBlock();
        return;
    }
    const bool wasFollowing = relationship_.following || relationship_.requested;
    const bool locked = account_.locked;
    const network::Endpoint endpoint =
        wasFollowing
            ? network::Endpoint::accounts::unfollow(account_.id)
            : network::Endpoint::accounts::follow(account_.id, true, false);
    changeRelationship(endpoint, [wasFollowing, locked](models::Relationship& r) {
        if (wasFollowing) {
            r.following = false;
            r.requested = false;
            r.notifying = false;
        } else if (locked) {
            r.requested = true;
        } else {
            r.following = true;
        }
    });
}

void ProfileController::toggleBlock()
{
    const bool nowOn = !relationship_.blocking;
    changeRelationship(network::Endpoint::accounts::block(account_.id, nowOn),
                       [nowOn](models::Relationship& r) {
                           r.blocking = nowOn;
                           if (nowOn) {
                               r.following = false;
                               r.followedBy = false;
                               r.requested = false;
                           }
                       });
}

void ProfileController::toggleMute()
{
    const bool nowOn = !relationship_.muting;
    changeRelationship(nowOn ? network::Endpoint::accounts::mute(account_.id, true, 0)
                             : network::Endpoint::accounts::unmute(account_.id),
                       [nowOn](models::Relationship& r) { r.muting = nowOn; });
}

void ProfileController::toggleShowBoosts()
{
    if (!relationship_.following) {
        return;
    }
    const bool show = !relationship_.showingReblogs;
    changeRelationship(
        network::Endpoint::accounts::follow(account_.id, show, relationship_.notifying),
        [show](models::Relationship& r) { r.showingReblogs = show; },
        show ? tr("Their boosts will show in My Feed") : tr("Their boosts are hidden"));
}

void ProfileController::toggleNotify()
{
    if (!relationship_.following) {
        return;
    }
    const bool notify = !relationship_.notifying;
    changeRelationship(
        network::Endpoint::accounts::follow(account_.id, relationship_.showingReblogs, notify),
        [notify](models::Relationship& r) { r.notifying = notify; },
        notify ? tr("You'll be notified when they post")
               : tr("You won't be notified when they post"));
}

void ProfileController::toggleEndorse()
{
    const bool on = !relationship_.endorsed;
    changeRelationship(network::Endpoint::accounts::endorse(account_.id, on),
                       [on](models::Relationship& r) { r.endorsed = on; },
                       on ? tr("Featured on your profile") : tr("No longer featured"));
}

void ProfileController::setNote(const QString& text)
{
    const QString clean = text.trimmed();
    if (clean == relationship_.note) {
        return;
    }
    changeRelationship(network::Endpoint::accounts::note(account_.id, clean),
                       [clean](models::Relationship& r) { r.note = clean; },
                       clean.isEmpty() ? tr("Note removed") : tr("Note saved"));
}

void ProfileController::removeFromFollowers()
{
    if (!relationship_.followedBy) {
        return;
    }
    changeRelationship(network::Endpoint::accounts::removeFromFollowers(account_.id),
                       [](models::Relationship& r) { r.followedBy = false; },
                       tr("%1 no longer follows you").arg(displayName()));
}

void ProfileController::blockDomain()
{
    const QString host = remoteHost();
    if (client_ == nullptr || host.isEmpty()) {
        return;
    }
    const models::Relationship before = relationship_;
    relationship_.domainBlocking = true;
    Q_EMIT relationshipChanged();
    const QString id = account_.id;
    client_->send(network::Endpoint::moderation::blockDomain(host))
        .then(this, [this, before, id, host](const network::Result<network::Response>& r) {
            if (account_.id != id) {
                return;
            }
            if (!r) {
                relationship_ = before;
                Q_EMIT relationshipChanged();
                Q_EMIT actionFailed(failure(r.error()));
                return;
            }
            Q_EMIT actionDone(tr("Everyone on %1 is blocked").arg(host));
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
