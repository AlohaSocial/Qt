// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/SampleData.h"

#include <QJsonArray>
#include <QJsonDocument>

namespace aloha::ui {
namespace {

// URLs are written as ordinary escaped literals rather than raw strings:
// moc mis-lexes "//" inside a raw string literal. See 12 §2.
const char* const kTimelineJson = R"JSON([
{
  "id": "110001", "uri": "https:\/\/cloud.example\/s\/110001",
  "created_at": "%NOW-4m%",
  "content": "<p>Finally got the transcoding ladder working on our instance. Uploading a 4K clip now renders three rungs and the player picks the right one on its own.</p><p>Details in the thread ↓</p>",
  "visibility": "public", "replies_count": 7, "reblogs_count": 23, "favourites_count": 91,
  "favourited": true,
  "account": {"id":"1","username":"karl","acct":"karl","display_name":"Karl","avatar":"",
              "followers_count":2140,"following_count":310,"statuses_count":890}
},
{
  "id": "110002", "uri": "https:\/\/cloud.example\/s\/110002",
  "created_at": "%NOW-22m%",
  "content": "<p>A short vertical clip, 24 seconds. This one should land in Shorts rather than Video.</p>",
  "visibility": "public", "replies_count": 2, "reblogs_count": 4, "favourites_count": 18,
  "media_attachments": [
    {"id":"9001","type":"video","url":"https:\/\/cloud.example\/media\/9001.mp4",
     "preview_url":"https:\/\/cloud.example\/media\/9001.jpg",
     "description":"A cat knocking a pen off a desk, repeatedly.",
     "blurhash":"LEHV6nWB2yk8pyo0adR*.7kCMdnj",
     "meta":{"original":{"width":720,"height":1280,"duration":24}}}],
  "account": {"id":"2","username":"mira","acct":"mira@remote.example","display_name":"Mira Okonkwo",
              "avatar":"", "followers_count":540,"following_count":221,"statuses_count":3100}
},
{
  "id": "110003", "uri": "https:\/\/cloud.example\/s\/110003",
  "created_at": "%NOW-1h%",
  "spoiler_text": "Conference talk spoilers",
  "sensitive": true,
  "content": "<p>The <strong>keynote</strong> ended with a live migration of a running instance between two data centres. No dropped requests. <em>Nobody</em> expected that.</p>",
  "visibility": "public", "replies_count": 41, "reblogs_count": 210, "favourites_count": 688,
  "account": {"id":"3","username":"dev","acct":"dev@fosstodon.example","display_name":"Ana Ruiz",
              "avatar":"","followers_count":12400,"following_count":180,"statuses_count":7700}
},
{
  "id": "110004", "uri": "https:\/\/cloud.example\/s\/110004",
  "created_at": "%NOW-2h%",
  "content": "<p>boost with a comment isn't a thing here, so: this.</p>",
  "visibility": "public", "replies_count": 0, "reblogs_count": 1, "favourites_count": 6,
  "account": {"id":"1","username":"karl","acct":"karl","display_name":"Karl","avatar":""},
  "reblog": {
    "id": "110005", "uri": "https:\/\/remote.example\/s\/5",
    "created_at": "%NOW-3h%",
    "content": "<p>Reminder that <a href=\"https:\/\/remote.example\/tags\/activitypub\" class=\"mention hashtag\">#<span>ActivityPub</span></a> turns eight this year, and the spec has outlived three of the companies that said it wouldn't work.</p>",
    "visibility": "public", "replies_count": 12, "reblogs_count": 340, "favourites_count": 900,
    "tags": [{"name":"ActivityPub","url":"https:\/\/remote.example\/tags\/activitypub"}],
    "account": {"id":"4","username":"evan","acct":"evan@remote.example","display_name":"Evan P.",
                "avatar":"","followers_count":30100,"following_count":400,"statuses_count":21000}
  }
},
{
  "id": "110006", "uri": "https:\/\/cloud.example\/s\/110006",
  "created_at": "%NOW-5h%",
  "content": "<p>Three photographs from the coast walk this morning.</p>",
  "visibility": "unlisted", "replies_count": 3, "reblogs_count": 8, "favourites_count": 54,
  "media_attachments": [
    {"id":"9101","type":"image","url":"https:\/\/cloud.example\/media\/9101.jpg",
     "description":"A long exposure of waves over dark rocks at dawn.",
     "blurhash":"L6PZfSjE.AyE_3t7t7R**0o#DgR4","meta":{"original":{"width":1600,"height":1067}}},
    {"id":"9102","type":"image","url":"https:\/\/cloud.example\/media\/9102.jpg",
     "description":"","meta":{"original":{"width":1600,"height":1067}}},
    {"id":"9103","type":"image","url":"https:\/\/cloud.example\/media\/9103.jpg",
     "description":"Gulls on a breakwater.","meta":{"original":{"width":1067,"height":1600}}}],
  "account": {"id":"5","username":"lene","acct":"lene@pixel.example","display_name":"Lene Dahl",
              "avatar":"","followers_count":890,"following_count":612,"statuses_count":430}
},
{
  "id": "110007", "uri": "https:\/\/cloud.example\/s\/110007",
  "created_at": "%NOW-9h%",
  "content": "<p>Poll: what should the default theme be?</p>",
  "visibility": "public", "replies_count": 15, "reblogs_count": 2, "favourites_count": 31,
  "poll": {"id":"77","expires_at":"%NOW+20h%","expired":false,"multiple":false,
           "votes_count":412,"voted":false,
           "options":[{"title":"System","votes_count":233},
                      {"title":"Warm Light","votes_count":98},
                      {"title":"Black","votes_count":81}]},
  "account": {"id":"1","username":"karl","acct":"karl","display_name":"Karl","avatar":""}
},
{
  "id": "110008", "uri": "https:\/\/cloud.example\/s\/110008",
  "created_at": "%NOW-2d%",
  "content": "<p>Long read on federated moderation, by someone who actually runs a server:</p>",
  "visibility": "public", "replies_count": 6, "reblogs_count": 44, "favourites_count": 120,
  "card": {"url":"https:\/\/example.org\/moderation","title":"What moderating 40,000 accounts taught me",
           "description":"Three years of reports, appeals, and the things no policy document prepares you for.",
           "type":"link","provider_name":"example.org","width":1200,"height":630},
  "account": {"id":"3","username":"dev","acct":"dev@fosstodon.example","display_name":"Ana Ruiz","avatar":""}
}
])JSON";

QString withTimestamps()
{
    QString json = QString::fromUtf8(kTimelineJson);
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const auto stamp = [&](const QString& token, qint64 secs) {
        json.replace(token, now.addSecs(secs).toString(Qt::ISODateWithMs));
    };
    stamp(QStringLiteral("%NOW-4m%"),  -4 * 60);
    stamp(QStringLiteral("%NOW-22m%"), -22 * 60);
    stamp(QStringLiteral("%NOW-1h%"),  -3600);
    stamp(QStringLiteral("%NOW-2h%"),  -2 * 3600);
    stamp(QStringLiteral("%NOW-3h%"),  -3 * 3600);
    stamp(QStringLiteral("%NOW-5h%"),  -5 * 3600);
    stamp(QStringLiteral("%NOW-9h%"),  -9 * 3600);
    stamp(QStringLiteral("%NOW-2d%"),  -2 * 86400);
    stamp(QStringLiteral("%NOW+20h%"),  20 * 3600);
    return json;
}

}  // namespace

QList<models::Status> sampleTimeline()
{
    const QJsonDocument doc = QJsonDocument::fromJson(withTimestamps().toUtf8());
    int failures = 0;
    // The same lossy decoder a real page goes through — 04 §2 rule 1.
    QList<models::Status> out =
        models::lossyArray<models::Status>(doc.array(), &failures);
    Q_ASSERT(failures == 0);
    return out;
}

}  // namespace aloha::ui
