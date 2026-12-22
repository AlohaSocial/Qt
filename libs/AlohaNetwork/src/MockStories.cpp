// SPDX-License-Identifier: GPL-3.0-or-later
// The mock server's story answers: PixelfedController::storiesReact,
// storiesComment, storiesViewers and storiesReactions, with the rules of
// StoryInteractionService. A story of somebody one does not follow, one that
// is over and one that never was are the same 404.

#include "aloha/network/testing/MockServer.h"

#include <QJsonDocument>
#include <QDateTime>
#include <QJsonObject>
#include <QUrlQuery>

namespace aloha::network::testing {
namespace {

QByteArray said(const QJsonObject& o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

QByteArray error(const QString& text)
{
    return said({{QStringLiteral("error"), text}});
}

QJsonObject person(const QString& id, const QString& name)
{
    return {{QStringLiteral("id"), id},
            {QStringLiteral("username"), name},
            {QStringLiteral("acct"), name},
            {QStringLiteral("display_name"), name},
            {QStringLiteral("url"), QStringLiteral("https://cloud.example/@") + name}};
}

}  // namespace

std::optional<MockServer::Route> MockServer::storiesRoute(QString path, const QUrlQuery& query,
                                                          const QByteArray& method,
                                                          const QByteArray& body,
                                                          const QByteArray& authorization)
{
    if (!pathIsUnderApiBase(path) || !path.startsWith(QLatin1String("/api/v1.2/stories/"))
        || flavour_ == Flavour::Mastodon43) {
        return std::nullopt;
    }
    const QString what = path.section(u'/', 4);
    const bool writes = what == QLatin1String("react") || what == QLatin1String("comment");
    const bool reads = what == QLatin1String("viewers") || what == QLatin1String("reactions");
    if ((!writes || method != "POST") && (!reads || method != "GET")) {
        return std::nullopt;
    }
    if (!authorization.startsWith("Bearer ")) {
        return Route{401, error(QStringLiteral("the access_token was revoked"))};
    }
    const QUrlQuery form(writes ? QString::fromUtf8(body) : query.toString(QUrl::FullyEncoded));
    const QString sid = form.queryItemValue(QStringLiteral("sid"));
    const int owner = sid.toInt() / 10;
    const int which = sid.toInt() % 10;
    const bool mine = QString::number(owner) == caller_.first;
    if (owner < 1 || owner > storyPeople_ || which < 1 || which > 2 || (reads && !mine)) {
        return Route{404, error(QStringLiteral("Record not found"))};
    }
    if (what == QLatin1String("viewers")) {
        QJsonArray people;
        for (int n = 2; n <= 4; ++n) {
            people.append(person(QString::number(n), QStringLiteral("friend%1").arg(n)));
        }
        return Route{200, QJsonDocument(people).toJson(QJsonDocument::Compact)};
    }
    if (what == QLatin1String("reactions")) {
        return Route{200, said({{QStringLiteral("reactions"), storyAnswers_.value(sid)}})};
    }

    const bool reply = what == QLatin1String("comment");
    QString content = form.queryItemValue(reply ? QStringLiteral("caption") : QStringLiteral("reaction"),
                                          QUrl::FullyDecoded).trimmed();
    if (content.isEmpty()) {
        return Route{422, error(QStringLiteral("there is nothing in this"))};
    }
    const int longest = reply ? 500 : 20;
    if (content.toUcs4().size() > longest) {
        return Route{422, error(QStringLiteral("at most %1 characters").arg(longest))};
    }
    QJsonArray& answers = storyAnswers_[sid];
    if (answers.size() >= 5) {   // StoryInteraction::MAX_PER_ACTOR; one asker here
        return Route{422, error(QStringLiteral("this account has already answered this short 5 times"))};
    }
    const QJsonObject answer{
        {QStringLiteral("id"), QString::number(answers.size() + 1)},
        {QStringLiteral("story_id"), sid},
        {QStringLiteral("type"), reply ? QStringLiteral("reply") : QStringLiteral("reaction")},
        {QStringLiteral("content"), content},
        {QStringLiteral("created_at"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
        {QStringLiteral("account"), person(caller_.first, caller_.second)}};
    answers.append(answer);
    return Route{200, said(answer)};
}

}  // namespace aloha::network::testing
