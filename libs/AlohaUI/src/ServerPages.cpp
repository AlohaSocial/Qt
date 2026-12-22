// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ServerPages.h"

#include "aloha/html/Parser.h"
#include "aloha/network/SocialEndpoints.h"
#include "aloha/ui/AccountMoving.h"
#include "aloha/ui/ForYou.h"
#include "aloha/ui/VideoDetails.h"

#include <QRegularExpression>
#include <QDate>
#include <QDir>
#include <QJsonArray>
#include <QQmlEngine>
#include <QStandardPaths>

#include <algorithm>
#include <utility>

namespace aloha::ui {

namespace social = network::social;

ServerPages::ServerPages(QObject* parent)
    : QObject(parent), calls_(new QObject(this)), forYou_(new ForYou(this)), moving_(new AccountMoving(this))
{
}

void ServerPages::setAccount(network::ApiClient* client, const QString& accountId, const QString& username)
{
    username_ = username;
    if (client == client_ && accountId == accountId_) {
        return;
    }
    client_ = client;
    accountId_ = accountId;
    calls_->deleteLater();
    // At once, not when the event loop comes round to it: an answer may be
    // next in the queue.
    const QList<ApiCall*> pending = calls_->findChildren<ApiCall*>(Qt::FindDirectChildrenOnly);
    for (ApiCall* c : pending) {
        disconnect(c, &ApiCall::finished, nullptr, nullptr);
    }
    calls_ = new QObject(this);
    forYou_->reset();
    forYou_->refresh();
    Q_EMIT accountChanged();
}

void ServerPages::open(const QString& page, const QVariantMap& about)
{
    if (available()) {
        Q_EMIT openRequested(page, about);
    }
}

ApiCall* ServerPages::forQml(ApiCall* c)
{
    QQmlEngine::setObjectOwnership(c, QQmlEngine::CppOwnership);
    return c;
}

ApiCall* ServerPages::call(const network::Endpoint& endpoint, ApiCall::Shape shape)
{
    return forQml(new ApiCall(client_, endpoint, calls_, std::move(shape)));
}

QObject* ServerPages::download(const network::Endpoint& endpoint, const QUrl& file)
{
    return forQml(new ApiCall(client_, endpoint, file.toLocalFile(), calls_));
}

ApiCall::Shape ServerPages::listUnder(const QString& key)
{
    return [key](const QVariant& answer) -> QVariant { return answer.toMap().value(key).toList(); };
}

// -- For you ------------------------------------------------------------------------

QObject* ServerPages::interests() { return call(social::interests()); }
QObject* ServerPages::setInterestSettings(const QVariantMap& changes)
{
    return call(social::setInterestSettings(changes));
}
QObject* ServerPages::resetInterests() { return call(social::resetInterests()); }

// -- Bluesky ------------------------------------------------------------------------

QObject* ServerPages::blueskyIdentity() { return call(social::blueskyIdentity()); }
QObject* ServerPages::setBlueskyActive(bool active) { return call(social::setBlueskyActive(active)); }
QObject* ServerPages::setBlueskyPublishBlocks(bool publish) { return call(social::setBlueskyPublishBlocks(publish)); }
QObject* ServerPages::setBlueskyHandle(const QString& handle, const QString& password)
{
    return call(social::setBlueskyHandle(handle.trimmed(), password));
}
QObject* ServerPages::removeBlueskyHandle() { return call(social::removeBlueskyHandle()); }
QObject* ServerPages::blueskyFollowFrom(const QString& account)
{
    return call(social::blueskyFollowFrom(account.trimmed()));
}
QObject* ServerPages::blueskyFeeds() { return call(social::blueskyFeeds(), listUnder(QStringLiteral("feeds"))); }
QObject* ServerPages::blueskySuggestedFeeds()
{
    return call(social::blueskySuggestedFeeds(), listUnder(QStringLiteral("feeds")));
}
QObject* ServerPages::saveBlueskyFeed(const QString& uri) { return call(social::saveBlueskyFeed(uri)); }
QObject* ServerPages::removeBlueskyFeed(const QString& uri) { return call(social::removeBlueskyFeed(uri)); }
QObject* ServerPages::blueskyTrends() { return call(social::blueskyTrends(), listUnder(QStringLiteral("trends"))); }
QObject* ServerPages::blueskySuggestions()
{
    return call(social::blueskySuggestions(), listUnder(QStringLiteral("accounts")));
}
void ServerPages::openBlueskyFeed(const QString& uri, const QString& title)
{
    if (available()) {
        Q_EMIT feedRequested(social::blueskyTimeline(uri), title, {});
    }
}

// -- Discover ------------------------------------------------------------------------------

QObject* ServerPages::popularMedia(const QString& kind, int offset) { return call(social::popularMedia(kind, offset)); }
QObject* ServerPages::starterPacks() { return call(social::starterPacks()); }
QObject* ServerPages::starterPack(const QString& slug) { return call(social::starterPack(slug)); }
QObject* ServerPages::followStarterPack(const QString& slug)
{
    return call(social::followStarterPack(slug), listUnder(QStringLiteral("followed")));
}

// -- The top of one's profile ------------------------------------------------------------

QObject* ServerPages::featuredTags() { return call(social::featuredTags()); }
QObject* ServerPages::featuredTagSuggestions() { return call(social::featuredTagSuggestions()); }

QObject* ServerPages::featureTag(const QString& name)
{
    ApiCall* c = call(social::featureTag(name));
    connect(c, &ApiCall::finished, this, [this](bool ok) { if (ok) Q_EMIT ownProfileChanged(); });
    return c;
}

QString ServerPages::hashtagIn(const QString& typed)
{
    // FeaturedTagsRequest::normaliseHashtag(), except that a name too long is
    // refused here where the server would cut it.
    static const QRegularExpression tag(QStringLiteral("^#*([\\p{L}\\p{N}_]{1,127})$"),
                                        QRegularExpression::UseUnicodePropertiesOption);
    return tag.match(typed.trimmed()).captured(1).toLower();
}

QObject* ServerPages::unfeatureTag(const QString& id)
{
    ApiCall* c = call(social::unfeatureTag(id));
    connect(c, &ApiCall::finished, this, [this](bool ok) { if (ok) Q_EMIT ownProfileChanged(); });
    return c;
}

// -- Collections ---------------------------------------------------------------------------

QObject* ServerPages::collectionsOf(const QString& accountId) { return call(social::collectionsOf(accountId)); }
void ServerPages::openCollection(const QString& id, const QString& title, const QString& description)
{
    if (available() && !id.isEmpty()) {
        Q_EMIT feedRequested(social::collectionItems(id), title, description);
    }
}

// -- Video ---------------------------------------------------------------------------------

QObject* ServerPages::videoDetails(const QString& statusId)
{
    return call(network::Endpoint::statuses::fetch(statusId), [](const QVariant& answer) -> QVariant {
        const auto post = models::Status::fromJson(QJsonObject::fromVariantMap(answer.toMap()));
        return post ? video::details(*post) : QVariantMap{};
    });
}

// -- About one post ------------------------------------------------------------------------

ApiCall* ServerPages::amend(ApiCall* c, const QString& statusId, std::function<QJsonObject(const QVariant&)> read)
{
    connect(c, &ApiCall::finished, this, [this, statusId, read = std::move(read)](bool ok, const QVariant& data) {
        if (ok) {
            Q_EMIT postAmended(statusId, read(data));
        }
    });
    return c;
}

void ServerPages::openPlace(const QVariantMap& place)
{
    const QString id = place.value(QStringLiteral("id")).toString();
    if (!available() || id.isEmpty()) {
        return;
    }
    const QString name = place.value(QStringLiteral("name")).toString();
    const QString country = place.value(QStringLiteral("country")).toString();
    Q_EMIT feedRequested(social::placeTimeline(id),
                         name.isEmpty() ? tr("Place") : country.isEmpty() ? name : name + QStringLiteral(", ") + country,
                         tr("Public posts made here."));
}

QObject* ServerPages::tagPeople(const QString& statusId, const QStringList& accounts)
{
    const QString key = QStringLiteral("tagged_people");
    return amend(call(social::tagPeople(statusId, accounts), listUnder(key)), statusId,
                 [key](const QVariant& people) { return QJsonObject{{key, QJsonArray::fromVariantList(people.toList())}}; });
}

void ServerPages::takeMyNameOff(const QString& statusId, const QVariantList& others)
{
    ApiCall* c = amend(call(social::takeMyNameOff(statusId)), statusId, [others](const QVariant&) {
        return QJsonObject{{QStringLiteral("tagged_people"), QJsonArray::fromVariantList(others)}};
    });
    connect(c, &ApiCall::finished, this, [this](bool ok, const QVariant&, const QString& error) {
        Q_EMIT message(ok ? tr("Your name is off this photo.") : error);
    });
}

void ServerPages::setReplyHidden(const QString& statusId, bool hidden)
{
    const auto marked = [](bool on) {
        return QJsonObject{{QStringLiteral("hidden_by_author"), on ? QJsonValue(true) : QJsonValue()}};
    };
    Q_EMIT postAmended(statusId, marked(hidden));
    connect(call(social::setReplyHidden(statusId, hidden)), &ApiCall::finished, this,
            [this, statusId, hidden, marked](bool ok, const QVariant&, const QString& error) {
                if (!ok) {
                    Q_EMIT postAmended(statusId, marked(!hidden));
                    Q_EMIT message(error);
                }
            });
}

void ServerPages::setInteractionPolicy(const QString& statusId, const QString& field, const QString& value)
{
    ApiCall* c = amend(call(social::setInteractionPolicy(statusId, field, value)), statusId, [](const QVariant& post) {
        QJsonObject now;
        for (const char* key : {"reply_policy", "quote_approval"}) {
            now.insert(QLatin1String(key), QJsonValue::fromVariant(post.toMap().value(QLatin1String(key))));
        }
        return now;
    });
    const bool replies = field == QLatin1String("reply_policy");
    connect(c, &ApiCall::finished, this, [this, replies](bool ok, const QVariant&, const QString& error) {
        Q_EMIT message(!ok ? error : replies ? tr("Changed who can reply.") : tr("Changed who may quote this post."));
    });
}

// -- Held posts, calendar ---------------------------------------------------------------

QVariant ServerPages::shapeHeld(const QVariant& answer)
{
    // {held: [post], reasons: [text]}: the reasons stand beside the posts, in
    // the same order.
    const QVariantMap map = answer.toMap();
    const QVariantList held = map.value(QStringLiteral("held")).toList();
    const QVariantList reasons = map.value(QStringLiteral("reasons")).toList();
    QVariantList rows;
    for (qsizetype i = 0; i < held.size(); ++i) {
        QVariantMap row = held.at(i).toMap();
        row.insert(QStringLiteral("why"), i < reasons.size() ? reasons.at(i).toString() : QString());
        rows.append(row);
    }
    return rows;
}

QObject* ServerPages::heldPosts() { return call(social::heldPosts(), &ServerPages::shapeHeld); }
QObject* ServerPages::withdrawHeldPost(const QString& id) { return call(social::withdrawHeldPost(id)); }

void ServerPages::importEvent(const QString& statusId)
{
    auto* c = new ApiCall(client_, social::importEvent(statusId), calls_);
    connect(c, &ApiCall::finished, this, [this](bool ok, const QVariant& data, const QString& error) {
        const QVariantMap answer = data.toMap();
        const QString calendar = answer.value(QStringLiteral("calendar")).toString();
        Q_EMIT message(!ok ? error
                       : answer.value(QStringLiteral("already_imported")).toBool()
                           ? tr("It is in your calendar already.")
                       : calendar.isEmpty() ? tr("Added to your calendar.")
                                            : tr("Added to your calendar “%1”.").arg(calendar));
    });
}

ApiCall* ServerPages::prepared(ApiCall::Prepare prepare, ApiCall::Shape shape)
{
    return forQml(new ApiCall(client_, std::move(prepare), calls_, std::move(shape)));
}

// -- Switches ----------------------------------------------------------------------------

QObject* ServerPages::aiContent() { return call(social::aiContent()); }
QObject* ServerPages::setHideAiContent(bool hide) { return call(social::setHideAiContent(hide)); }
QObject* ServerPages::filesComments() { return call(social::filesComments()); }
QObject* ServerPages::setFilesComments(bool enabled) { return call(social::setFilesComments(enabled)); }
QObject* ServerPages::directMessages() { return call(social::directMessages()); }
QObject* ServerPages::setDirectMessages(const QString& from) { return call(social::setDirectMessages(from)); }
QObject* ServerPages::notificationDelivery() { return call(social::notificationDelivery()); }
QObject* ServerPages::setNotificationDelivery(const QVariantMap& changes)
{
    return call(social::setNotificationDelivery(changes));
}

QObject* ServerPages::allowedSenders() { return call(social::allowedSenders()); }
QObject* ServerPages::stopAllowing(const QString& accountId) { return call(social::stopAllowing(accountId)); }

// -- Apps, channels -------------------------------------------------------------------------

QObject* ServerPages::authorizedApps() { return call(social::authorizedApps()); }
QObject* ServerPages::revokeApp(const QString& id) { return call(social::revokeApp(id)); }
QObject* ServerPages::channels() { return call(social::channels(), listUnder(QStringLiteral("channels"))); }
QObject* ServerPages::createChannel(const QString& handle, const QString& name, const QString& description)
{
    return call(social::createChannel(handle.trimmed(), name.trimmed(), description.trimmed()));
}
QObject* ServerPages::updateChannel(const QString& id, const QString& name, const QString& description)
{
    return call(social::updateChannel(id, name.trimmed(), description.trimmed()));
}

// -- Your data out -----------------------------------------------------------------------------

QObject* ServerPages::startExport() { return call(social::writeArchive()); }
QObject* ServerPages::exportAccount(const QUrl& file) { return download(social::exportAccount(), file); }
QObject* ServerPages::exportList(const QString& kind, const QUrl& file)
{
    return download(social::exportList(kind), file);
}

QUrl ServerPages::suggestedFile(const QString& what, const QString& suffix) const
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    const QStringList parts{QStringLiteral("aloha-social"), username_, what,
                            QDate::currentDate().toString(Qt::ISODate)};
    QStringList named;
    std::copy_if(parts.begin(), parts.end(), std::back_inserter(named),
                 [](const QString& p) { return !p.isEmpty(); });
    return QUrl::fromLocalFile(QDir(folder).filePath(named.join(u'-') + u'.' + suffix));
}

// -- Looking back --------------------------------------------------------------------------------

QObject* ServerPages::delivery(const QString& statusId) { return call(social::delivery(statusId)); }
QObject* ServerPages::statistics(int days, bool fresh) { return call(social::statistics(days, fresh)); }
QObject* ServerPages::exportStatistics(int days, const QUrl& file)
{
    return download(social::exportStatistics(days), file);
}

QString ServerPages::excerpt(const QVariantMap& status)
{
    return html::Parser::plainText(status.value(QStringLiteral("content")).toString()).simplified().left(240);
}

QVariant ServerPages::shapeAnnualReports(const QVariant& answer)
{
    const QVariantMap map = answer.toMap();
    QVariantMap statuses;
    for (const QVariant& s : map.value(QStringLiteral("statuses")).toList()) {
        statuses.insert(s.toMap().value(QStringLiteral("id")).toString(), s);
    }
    QVariantList out;
    for (const QVariant& r : map.value(QStringLiteral("annual_reports")).toList()) {
        const QVariantMap report = r.toMap();
        const QVariantMap data = report.value(QStringLiteral("data")).toMap();
        int posts = 0;
        int followers = 0;
        const QVariantList months = data.value(QStringLiteral("time_series")).toList();
        for (const QVariant& m : months) {
            posts += m.toMap().value(QStringLiteral("statuses")).toInt();
            followers += m.toMap().value(QStringLiteral("followers")).toInt();
        }
        // The same post is often best at two things; it is shown once, for
        // the first of them.
        QVariantList best;
        QStringList seen;
        const QVariantMap top = data.value(QStringLiteral("top_statuses")).toMap();
        for (const char* kind : {"by_reblogs", "by_replies", "by_favourites"}) {
            const QString id = top.value(QLatin1String(kind)).toString();
            if (statuses.contains(id) && !seen.contains(id)) {
                seen.append(id);
                best.append(QVariantMap{{QStringLiteral("kind"), QLatin1String(kind)},
                                        {QStringLiteral("status"), statuses.value(id)},
                                        {QStringLiteral("excerpt"), excerpt(statuses.value(id).toMap())}});
            }
        }
        out.append(QVariantMap{
            {QStringLiteral("year"), report.value(QStringLiteral("year")).toInt()},
            {QStringLiteral("archetype"), data.value(QStringLiteral("archetype"))},
            {QStringLiteral("months"), months},
            {QStringLiteral("posts"), posts},
            {QStringLiteral("followers"), followers},
            {QStringLiteral("hashtags"), data.value(QStringLiteral("top_hashtags")).toList()},
            {QStringLiteral("best"), best},
        });
    }
    return out;
}

QObject* ServerPages::annualReports() { return call(social::annualReports(), &ServerPages::shapeAnnualReports); }
void ServerPages::markAnnualReportRead(int year) { call(social::markAnnualReportRead(year)); }
QObject* ServerPages::onThisDay() { return call(social::onThisDay()); }
QObject* ServerPages::recap() { return call(social::recap()); }
QObject* ServerPages::setRecap(bool enabled) { return call(social::setRecap(enabled)); }

}  // namespace aloha::ui
