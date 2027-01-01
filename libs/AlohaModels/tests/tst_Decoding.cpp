// SPDX-License-Identifier: GPL-3.0-or-later
// NOTE: JSON fixtures below escape the solidus (https:\/\/) because moc
// mis-lexes "//" inside a raw string literal as a comment start and silently
// drops the enclosing class. JSON treats \/ as /, so the decoded value is
// unchanged. See 12 §2.
//
// 12 §2 — wire-type decoding, including the known-malformed cases: empty
// avatar, absent poll, meta as [], ids as numbers and as strings.

#include <QTest>

#include "aloha/models/Announcement.h"
#include "aloha/models/ContentClassifier.h"
#include "aloha/models/Filter.h"
#include "aloha/models/Instance.h"
#include "aloha/models/Nextcloud.h"
#include "aloha/models/Notification.h"
#include "aloha/models/Preferences.h"
#include "aloha/models/Relationship.h"
#include "aloha/models/ServerCapabilities.h"
#include "aloha/models/Status.h"

#include <QJsonDocument>

using namespace aloha::models;

namespace {

QJsonObject obj(const char* json)
{
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(QByteArray(json), &err);
    Q_ASSERT(err.error == QJsonParseError::NoError);
    return doc.object();
}

QJsonArray arr(const char* json)
{
    return QJsonDocument::fromJson(QByteArray(json)).array();
}

const char* kMinimalAccount = R"({"id":"1","username":"alice","acct":"alice"})";

QJsonObject statusWith(const QString& extra)
{
    const QString json = QStringLiteral(
        R"({"id":"99","uri":"https:\/\/e/1","content":"<p>hi</p>",)"
        R"("account":{"id":"1","username":"alice","acct":"alice"}%1})")
        .arg(extra.isEmpty() ? QString() : QStringLiteral(",") + extra);
    return QJsonDocument::fromJson(json.toUtf8()).object();
}

}  // namespace

class TestDecoding : public QObject {
    Q_OBJECT

private slots:
    // ---- Rule 4: ids are strings, always, from strings or numbers --------

    void idsDecodeFromStringAndNumber()
    {
        QCOMPARE(readId(QJsonValue(QStringLiteral("abc"))), QStringLiteral("abc"));
        QCOMPARE(readId(QJsonValue(42)), QStringLiteral("42"));
        QCOMPARE(readId(QJsonValue(QJsonValue::Null)), QString());
        // A Mastodon snowflake arrives as a string and must survive intact;
        // parsing it as an integer would truncate it.
        const QString snowflake = QStringLiteral("109252111866949271");
        QCOMPARE(readId(QJsonValue(snowflake)), snowflake);
    }

    void numericNidDecodesWithoutScientificNotation()
    {
        // Nextcloud Social uses numeric nids. QString::number on a double
        // defaults to 'g' and would render 1e+06 for a seven-digit id.
        QCOMPARE(readId(QJsonValue(1000000)), QStringLiteral("1000000"));
    }

    // ---- Rule 2: empty avatar is absence, not failure -------------------

    void emptyAvatarIsAbsentNotFatal()
    {
        const auto a = Account::fromJson(obj(
            R"({"id":"1","username":"alice","acct":"alice","avatar":"","header":""})"));
        QVERIFY(a.has_value());
        QVERIFY(!a->avatar.has_value());
        QVERIFY(!a->header.has_value());
        QCOMPARE(a->username, QStringLiteral("alice"));
    }

    void roleParmissionsReadAsStringOrNumber()
    {
        // G94 — Mastodon and Nextcloud Social send the bitmask as a string.
        const auto text = Account::fromJson(obj(
            R"({"id":"1","username":"a","acct":"a","role":{"permissions":"1048575"}})"));
        QVERIFY(text.has_value());
        QCOMPARE(text->rolePermissions, 1048575);
        const auto number = Account::fromJson(obj(R"({"id":"1","username":"a","acct":"a","role":{"permissions":16}})"));
        QCOMPARE(number->rolePermissions, 16);
        const auto none = Account::fromJson(obj(R"({"id":"1","username":"a","acct":"a"})"));
        QCOMPARE(none->rolePermissions, 0);
    }

    void anEventIsReadAndKeptThroughTheCache()
    {
        // G44 — Nextcloud Social's `event` (from ActivityPub Event objects).
        const auto s = Status::fromJson(obj(
            "{\"id\":\"1\",\"uri\":\"u\",\"content\":\"\",\"created_at\":\"2026-12-01T10:00:00Z\",\"account\":{\"id\":\"2\",\"username\":\"club\",\"acct\":\"club\"},\"event\":{\"name\":\"Repair café\",\"start_time\":\"2026-12-20T14:00:00Z\",\"end_time\":\"2026-12-20T17:30:00Z\",\"location\":\"Library\",\"status\":\"tentative\",\"participation_url\":\"https://events.example/join\"}}"));
        QVERIFY(s.has_value());
        QVERIFY(s->event.has_value());
        QCOMPARE(s->event->name, QStringLiteral("Repair café"));
        QCOMPARE(s->event->start->toUTC().time().hour(), 14);
        QCOMPARE(s->event->status, QStringLiteral("tentative"));
        QCOMPARE(s->event->participationUrl->host(), QStringLiteral("events.example"));
        // The cache writes it back the way it reads it.
        const auto again = Status::fromJson(s->toJson());
        QCOMPARE(again->event->location, QStringLiteral("Library"));
        QCOMPARE(*again->event->end, *s->event->end);
    }

    void whatOnlyNextcloudSocialSaysIsKeptWhereItSaysSomething()
    {
        const auto s = Status::fromJson(obj(
            R"({"id":"5","account":{"id":"1","username":"alice","acct":"alice"},
                "place":{"id":"12","name":"Lisbon","country":"Portugal"},"tagged_people":[],
                "interest":null,"reply_policy":"followers","hidden_by_author":false,"can_hide":true,
                "local":true,"view_count":4})"));
        QVERIFY(s.has_value());
        QCOMPARE(s->social.keys(), (QStringList{QStringLiteral("can_hide"), QStringLiteral("place"), QStringLiteral("reply_policy")}));
        QCOMPARE(s->social.value(u"place").toObject().value(u"name").toString(), QStringLiteral("Lisbon"));
        const auto again = Status::fromJson(s->toJson());
        QCOMPARE(again->social, s->social);
    }

    void anEventWithoutAStartIsNoEvent()
    {
        const auto s = Status::fromJson(obj(
            "{\"id\":\"1\",\"uri\":\"u\",\"content\":\"\",\"account\":{\"id\":\"2\",\"username\":\"a\",\"acct\":\"a\"},\"event\":{\"name\":\"Someday\"}}"));
        QVERIFY(s.has_value());
        QVERIFY(!s->event.has_value());
    }

    void accountWithoutIdFails()
    {
        const auto a = Account::fromJson(obj(R"({"username":"alice"})"));
        QVERIFY(!a.has_value());
        QCOMPARE(a.error().pointer, QStringLiteral("/id"));
    }

    void namesAndPicturesFromElsewhereAreMadeSafe()
    {
        QJsonObject o;
        o[u"id"] = QStringLiteral("1");
        o[u"username"] = QStringLiteral("al\u202Eice");
        o[u"acct"] = QStringLiteral("al\u200Fice@a.example");
        o[u"display_name"] = QStringLiteral("Bob \u202Emoc.live\u2066\n\n\nX");
        // Windows would sign in to that server to fetch it.
        o[u"avatar"] = QStringLiteral("file://fileserver/share/a.png");
        o[u"header"] = QStringLiteral("https://a.example/h.png");
        const auto a = Account::fromJson(o);
        QVERIFY(a.has_value());
        QCOMPARE(a->username, QStringLiteral("alice"));
        QCOMPARE(a->acct, QStringLiteral("alice@a.example"));
        QCOMPARE(a->displayName, QStringLiteral("Bob moc.live X"));
        QVERIFY(!a->avatar.has_value());
        QVERIFY(a->header.has_value());
    }

    void displayNameFallsBackToUsername()
    {
        const auto a = Account::fromJson(obj(kMinimalAccount));
        QVERIFY(a.has_value());
        QCOMPARE(a->bestName(), QStringLiteral("alice"));
    }

    void handleCarriesHostForRemoteAccounts()
    {
        const auto local = Account::fromJson(obj(kMinimalAccount));
        QCOMPARE(local->handleWithHost(QStringLiteral("home.example")),
                 QStringLiteral("alice@home.example"));
        QCOMPARE(local->host(QStringLiteral("home.example")),
                 QStringLiteral("home.example"));

        const auto remote = Account::fromJson(
            obj(R"({"id":"2","username":"bob","acct":"bob@remote.example"})"));
        QVERIFY(remote->isRemote());
        QCOMPARE(remote->handleWithHost(QStringLiteral("home.example")),
                 QStringLiteral("bob@remote.example"));
        QCOMPARE(remote->host(QStringLiteral("home.example")),
                 QStringLiteral("remote.example"));
    }

    // ---- Rule 1: a malformed entity never fails its page ----------------

    void lossyArrayKeepsTheGoodElements()
    {
        // Nineteen of twenty, as 04 §2 rule 1 requires.
        QJsonArray page;
        for (int i = 0; i < 19; ++i) {
            page.append(statusWith(QString()));
        }
        page.append(obj(R"({"uri":"no-id-here"})"));   // the bad one

        int failures = 0;
        const QList<Status> statuses = lossyArray<Status>(page, &failures);
        QCOMPARE(statuses.size(), 19);
        QCOMPARE(failures, 1);
    }

    void lossyArrayCountsEveryFailure()
    {
        int failures = 0;
        const auto out = lossyArray<Account>(arr(R"([{"x":1},{"y":2}])"), &failures);
        QVERIFY(out.isEmpty());
        QCOMPARE(failures, 2);
    }

    // ---- Rule 2: meta as [] and absent poll -----------------------------

    void theSmallerPictureAndItsSize()
    {
        MediaAttachment a;
        a.url = QUrl(QStringLiteral("https://e.example/full.jpg"));
        QVERIFY(a.still().isEmpty());
        a.previewUrl = a.url;   // a server without one names the media itself
        QVERIFY(a.still().isEmpty());
        a.previewUrl = QUrl(QStringLiteral("https://e.example/small.jpg"));
        QCOMPARE(a.still(), *a.previewUrl);

        // Fitted into 800 × 800, unless stated or smaller to begin with.
        a.original.width = 4000;
        a.original.height = 2000;
        QCOMPARE(a.stillSize(), QSize(800, 400));
        a.original.width = 300;
        a.original.height = 200;
        QCOMPARE(a.stillSize(), QSize(300, 200));
        a.small.width = 640;
        a.small.height = 360;
        QCOMPARE(a.stillSize(), QSize(640, 360));
        const MediaAttachment unknown;
        QCOMPARE(unknown.stillSize(), QSize(800, 600));
    }

    void metaAsArrayDecodesAsEmptyRatherThanFailing()
    {
        const auto a = MediaAttachment::fromJson(obj(
            R"({"id":"7","type":"image","url":"https:\/\/e/i.jpg","meta":[]})"));
        QVERIFY(a.has_value());
        QCOMPARE(a->kind, AttachmentKind::Image);
        QVERIFY(!a->original.width.has_value());
    }

    void aGifIsKnownByItsTypeWhereTheServerSaysIt()
    {
        const auto moves = [](const char* json) {
            const auto a = MediaAttachment::fromJson(obj(json));
            // Kept in the store, it must still move tomorrow.
            const auto again = a ? MediaAttachment::fromJson(a->toJson()) : a;
            return a && again && a->isAnimated() && again->isAnimated();
        };
        // Nextcloud Social: an address without an ending, and `media_type`.
        QVERIFY(moves(R"({"id":"1","type":"image","url":"https:\/\/e/media/0a1b","media_type":"image\/gif"})"));
        QVERIFY(!moves(R"({"id":"1","type":"image","url":"https:\/\/e/media/0a1b","media_type":"image\/jpeg"})"));
        // Mastodon: a film it calls gifv, and nothing said about pictures.
        QVERIFY(moves(R"({"id":"1","type":"gifv","url":"https:\/\/e/a.mp4"})"));
        QVERIFY(moves(R"({"id":"1","type":"image","url":"https:\/\/e/a.GIF?1"})"));
        QVERIFY(!moves(R"({"id":"1","type":"image","url":"https:\/\/e/a.png"})"));
        QVERIFY(!moves(R"({"id":"1","type":"video","url":"https:\/\/e/a.mp4"})"));
    }

    void absentAndNullPollBothMeanNoPoll()
    {
        const auto absent = Status::fromJson(statusWith(QString()));
        QVERIFY(absent.has_value());
        QVERIFY(!absent->poll.has_value());

        const auto null = Status::fromJson(statusWith(QStringLiteral(R"("poll":null)")));
        QVERIFY(null.has_value());
        QVERIFY(!null->poll.has_value());
    }

    void pollWithHiddenTotalsDecodes()
    {
        const auto p = Poll::fromJson(obj(
            R"({"id":"3","votes_count":0,"voters_count":null,
                "options":[{"title":"a","votes_count":null},
                           {"title":"b","votes_count":null}]})"));
        QVERIFY(p.has_value());
        QCOMPARE(p->options.size(), 2);
        QVERIFY(!p->options[0].votesCount.has_value());
        QVERIFY(!p->votersCount.has_value());
    }

    // ---- Rule 3: unknown enum cases ------------------------------------

    void unknownEnumsDecodeToUnknownAndKeepTheRawString()
    {
        const auto s = Status::fromJson(
            statusWith(QStringLiteral(R"("visibility":"cosmic")")));
        QVERIFY(s.has_value());
        QCOMPARE(s->visibility, Visibility::Unknown);
        QCOMPARE(s->visibilityRaw, QStringLiteral("cosmic"));

        const auto n = Notification::fromJson(obj(
            R"({"id":"5","type":"something_new","created_at":"2026-01-01T00:00:00Z",
                "account":{"id":"1","username":"a","acct":"a"}})"));
        QVERIFY(n.has_value());
        QCOMPARE(n->kind, NotificationKind::Unknown);
        QCOMPARE(n->kindRaw, QStringLiteral("something_new"));
    }

    void knownEnumsRoundTrip()
    {
        for (const auto v : {Visibility::Public, Visibility::Unlisted,
                             Visibility::Private, Visibility::Direct}) {
            QCOMPARE(visibilityFromString(visibilityToString(v)), v);
        }
        for (const auto k : {AttachmentKind::Image, AttachmentKind::Gifv,
                             AttachmentKind::Video, AttachmentKind::Audio}) {
            QCOMPARE(attachmentKindFromString(attachmentKindToString(k)), k);
        }
        for (const auto c : {ContentKind::Text, ContentKind::Photo, ContentKind::Video,
                             ContentKind::Short, ContentKind::Audio, ContentKind::News}) {
            QCOMPARE(contentKindFromString(contentKindToString(c)), c);
        }
    }

    // ---- Rule 5: dates -------------------------------------------------

    void datesDecodeInEveryDocumentedForm()
    {
        QVERIFY(readDateTime(QJsonValue(QStringLiteral("2026-01-02T03:04:05.678Z"))));
        QVERIFY(readDateTime(QJsonValue(QStringLiteral("2026-01-02T03:04:05Z"))));
        // /api/v1/instance/activity keys weeks by unix seconds as a string.
        const auto unix = readDateTime(QJsonValue(QStringLiteral("1767330245")));
        QVERIFY(unix.has_value());
        QCOMPARE(unix->toSecsSinceEpoch(), 1767330245LL);
        QVERIFY(!readDateTime(QJsonValue(QStringLiteral(""))));
        QVERIFY(!readDateTime(QJsonValue(QJsonValue::Null)));
    }

    // ---- Boosts ---------------------------------------------------------

    void boostCarriesItsTargetAndDisplaysIt()
    {
        const QString inner = QStringLiteral(
            R"("reblog":{"id":"1","uri":"https:\/\/e/1","content":"<p>original</p>",)"
            R"("account":{"id":"2","username":"bob","acct":"bob"}})");
        const auto s = Status::fromJson(statusWith(inner));
        QVERIFY(s.has_value());
        QVERIFY(s->isBoost());
        QCOMPARE(s->displayed().content, QStringLiteral("<p>original</p>"));
        QCOMPARE(s->displayed().account.username, QStringLiteral("bob"));
        // The booster is still reachable.
        QCOMPARE(s->account.username, QStringLiteral("alice"));
    }

    void boostWithUndecodableTargetDegradesToAPlainRow()
    {
        const auto s = Status::fromJson(
            statusWith(QStringLiteral(R"("reblog":{"uri":"broken"})")));
        QVERIFY(s.has_value());     // the page survives
        QVERIFY(!s->isBoost());
    }

    // ---- Quotes, application, edit history: G32, G30, G37 --------------

    void aWrappedQuoteCarriesItsStateAndThePost()
    {
        // Mastodon 4.4: {state, quoted_status}.
        const auto s = Status::fromJson(statusWith(QStringLiteral(
            R"("quote":{"state":"accepted","quoted_status":{"id":"5","uri":"u",)"
            R"("content":"<p>quoted</p>","account":{"id":"3","username":"carol",)"
            R"("acct":"carol@c.example"}}})")));
        QVERIFY(s.has_value());
        QVERIFY(s->quote != nullptr);
        QCOMPARE(s->quote->account.acct, QStringLiteral("carol@c.example"));
        QCOMPARE(s->quoteState, QStringLiteral("accepted"));
        QCOMPARE(s->quoteOfId.value_or(QString()), QStringLiteral("5"));
    }

    void aBareQuoteIsTheQuotedStatusItself()
    {
        const auto s = Status::fromJson(statusWith(QStringLiteral(
            R"("quote_id":"6","quote":{"id":"6","uri":"u","content":"<p>q</p>",)"
            R"("account":{"id":"3","username":"carol","acct":"carol"}})")));
        QVERIFY(s.has_value());
        QVERIFY(s->quote != nullptr);
        QCOMPARE(s->quote->id, QStringLiteral("6"));
        QVERIFY(s->quoteState.isEmpty());
    }

    void aQuoteIdAloneIsFetchedLater()
    {
        const auto s = Status::fromJson(statusWith(QStringLiteral(
            R"("quote":{"state":"revoked","quoted_status_id":"8"})")));
        QVERIFY(s.has_value());
        QVERIFY(s->quote == nullptr);
        QCOMPARE(s->quoteOfId.value_or(QString()), QStringLiteral("8"));
        QCOMPARE(s->quoteState, QStringLiteral("revoked"));
    }

    void theApplicationIsReadAndAnEmptyOneIgnored()
    {
        const auto s = Status::fromJson(statusWith(QStringLiteral(
            R"("application":{"name":"Aloha Social","website":"https:\/\/aloha.example"})")));
        QVERIFY(s.has_value());
        QVERIFY(s->application.has_value());
        QCOMPARE(s->application->name, QStringLiteral("Aloha Social"));
        QCOMPARE(s->application->website.value_or(QUrl()).host(),
                 QStringLiteral("aloha.example"));

        const auto none = Status::fromJson(
            statusWith(QStringLiteral(R"("application":{"name":""})")));
        QVERIFY(!none->application.has_value());
    }

    void anEditVersionDecodes()
    {
        const auto e = StatusEdit::fromJson(obj(
            R"({"content":"<p>v1</p>","spoiler_text":"cw","sensitive":true,)"
            R"("created_at":"2026-12-01T10:00:00.000Z",)"
            R"("account":{"id":"1","username":"alice","acct":"alice"},)"
            R"("media_attachments":[],"poll":{"options":[{"title":"A"},{"title":"B"}]}})"));
        QVERIFY(e.has_value());
        QCOMPARE(e->content, QStringLiteral("<p>v1</p>"));
        QCOMPARE(e->spoilerText, QStringLiteral("cw"));
        QVERIFY(e->createdAt.has_value());
        QCOMPARE(e->pollOptions, (QStringList{QStringLiteral("A"), QStringLiteral("B")}));
    }

    // ---- ContentClassifier: 06 §4 --------------------------------------

    void classifiesTextAndPhoto()
    {
        QCOMPARE(ContentClassifier::classify(*Status::fromJson(statusWith(QString()))).kind,
                 ContentKind::Text);

        const auto photo = Status::fromJson(statusWith(QStringLiteral(
            R"("media_attachments":[{"id":"1","type":"image","url":"https:\/\/e/a.jpg"}])")));
        QCOMPARE(ContentClassifier::classify(*photo).kind, ContentKind::Photo);
    }

    void classifiesShortByAspectAndDuration()
    {
        // Portrait, 30 s: a short.
        const auto shortVid = Status::fromJson(statusWith(QStringLiteral(
            R"("media_attachments":[{"id":"1","type":"video","url":"https:\/\/e/v.mp4",)"
            R"("meta":{"original":{"width":720,"height":1280,"duration":30}}}])")));
        const auto r = ContentClassifier::classify(*shortVid);
        QCOMPARE(r.kind, ContentKind::Short);
        QVERIFY(!r.deferred);

        // Landscape, 30 s: promoted by the ≤60 s override.
        const auto wideShort = Status::fromJson(statusWith(QStringLiteral(
            R"("media_attachments":[{"id":"1","type":"video","url":"https:\/\/e/v.mp4",)"
            R"("meta":{"original":{"width":1920,"height":1080,"duration":30}}}])")));
        QCOMPARE(ContentClassifier::classify(*wideShort).kind, ContentKind::Short);

        // Landscape, 10 minutes: a video.
        const auto longVid = Status::fromJson(statusWith(QStringLiteral(
            R"("media_attachments":[{"id":"1","type":"video","url":"https:\/\/e/v.mp4",)"
            R"("meta":{"original":{"width":1920,"height":1080,"duration":600}}}])")));
        QCOMPARE(ContentClassifier::classify(*longVid).kind, ContentKind::Video);

        // Portrait but 4 minutes: over the 180 s ceiling, so a video.
        const auto tallLong = Status::fromJson(statusWith(QStringLiteral(
            R"("media_attachments":[{"id":"1","type":"video","url":"https:\/\/e/v.mp4",)"
            R"("meta":{"original":{"width":720,"height":1280,"duration":240}}}])")));
        QCOMPARE(ContentClassifier::classify(*tallLong).kind, ContentKind::Video);
    }

    void missingMetaDefersRatherThanGuessing()
    {
        const auto s = Status::fromJson(statusWith(QStringLiteral(
            R"("media_attachments":[{"id":"1","type":"video","url":"https:\/\/e/v.mp4"}])")));
        const auto r = ContentClassifier::classify(*s);
        QCOMPARE(r.kind, ContentKind::Video);   // provisionally excluded
        QVERIFY(r.deferred);

        // …and reclassifies once the player reports real dimensions.
        QCOMPARE(ContentClassifier::reclassify(*s, 720, 1280, 20), ContentKind::Short);
        QCOMPARE(ContentClassifier::reclassify(*s, 1920, 1080, 900), ContentKind::Video);
    }

    void shortTagPromotesButDoesNotOverrideTheDurationCeiling()
    {
        const auto tagged = Status::fromJson(statusWith(QStringLiteral(
            R"("tags":[{"name":"shorts","url":"https:\/\/e/t"}],)"
            R"("media_attachments":[{"id":"1","type":"video","url":"https:\/\/e/v.mp4",)"
            R"("meta":{"original":{"width":1920,"height":1080,"duration":120}}}])")));
        QCOMPARE(ContentClassifier::classify(*tagged).kind, ContentKind::Short);

        // A tagged 20-minute video is not a short.
        const auto taggedLong = Status::fromJson(statusWith(QStringLiteral(
            R"("tags":[{"name":"shorts","url":"https:\/\/e/t"}],)"
            R"("media_attachments":[{"id":"1","type":"video","url":"https:\/\/e/v.mp4",)"
            R"("meta":{"original":{"width":1920,"height":1080,"duration":1200}}}])")));
        QCOMPARE(ContentClassifier::classify(*taggedLong).kind, ContentKind::Video);
    }

    void audioWinsOverACoverImage()
    {
        const auto s = Status::fromJson(statusWith(QStringLiteral(
            R"("media_attachments":[{"id":"1","type":"audio","url":"https:\/\/e/a.mp3"},)"
            R"({"id":"2","type":"image","url":"https:\/\/e/cover.jpg"}])")));
        QCOMPARE(ContentClassifier::classify(*s).kind, ContentKind::Audio);
    }

    void severalVideosIsAVideoPostNotAShort()
    {
        const auto s = Status::fromJson(statusWith(QStringLiteral(
            R"("media_attachments":[)"
            R"({"id":"1","type":"video","url":"https:\/\/e/1.mp4","meta":{"original":{"width":720,"height":1280,"duration":10}}},)"
            R"({"id":"2","type":"video","url":"https:\/\/e/2.mp4","meta":{"original":{"width":720,"height":1280,"duration":10}}}])")));
        QCOMPARE(ContentClassifier::classify(*s).kind, ContentKind::Video);
    }

    void classifiesTheBoostedStatusNotTheBoost()
    {
        const QString inner = QStringLiteral(
            R"("reblog":{"id":"1","uri":"https:\/\/e/1","content":"",)"
            R"("account":{"id":"2","username":"bob","acct":"bob"},)"
            R"("media_attachments":[{"id":"9","type":"image","url":"https:\/\/e/a.jpg"}]})");
        const auto s = Status::fromJson(statusWith(inner));
        QCOMPARE(ContentClassifier::classify(*s).kind, ContentKind::Photo);
    }

    // ---- Instance and limits -------------------------------------------

    void instanceV2ReadsLimitsAndTheEmptySignals()
    {
        const auto i = Instance::fromJsonV2(obj(R"({
            "domain":"cloud.example","title":"Example","version":"29.0",
            "vapid_key":"",
            "configuration":{
                "urls":{},
                "statuses":{"max_characters":5000,"max_media_attachments":10,
                            "characters_reserved_per_url":23},
                "media_attachments":{"image_size_limit":10485760,
                                     "video_size_limit":2147483648,
                                     "supported_mime_types":["image/jpeg","video/mp4"]},
                "translation":{"enabled":true}}})"));
        QVERIFY(i.has_value());
        QCOMPARE(i->limits.maxCharacters, 5000);
        QCOMPARE(i->limits.maxMediaAttachments, 10);
        QCOMPARE(i->limits.videoSizeLimit, 2147483648LL);
        QCOMPARE(i->limits.supportedMimeTypes.size(), 2);
        QVERIFY(i->translationEnabled);
        // 08 §1 — "" and {} are the server saying no push and no streaming.
        QVERIFY(!i->vapidKey.has_value());
        QVERIFY(!i->streamingApi.has_value());
    }

    void instanceV1StatsAsArrayDoesNotBreakDecoding()
    {
        const auto i = Instance::fromJsonV1(obj(
            R"({"uri":"e.example","title":"E","stats":[],"urls":[]})"));
        QVERIFY(i.has_value());
        QCOMPARE(i->userCount, 0);
    }

    // ---- Preferences: the per-user break reminder. 02 §8 ------------------

    void preferencesCarryTheBreakReminderOnAlohaSocial()
    {
        const auto p = Preferences::fromJson(obj(R"({
            "posting:default:visibility":"public",
            "reading:expand:spoilers":false,
            "wellbeing:break_reminder_minutes":45})"));
        QCOMPARE(p.breakReminderMinutes, std::optional<int>{45});
        QCOMPARE(Preferences::fromJson(obj(R"({"wellbeing:break_reminder_minutes":0})"))
                     .breakReminderMinutes,
                 std::optional<int>{0});
        // Negative is off, never a negative limit.
        QCOMPARE(Preferences::fromJson(obj(R"({"wellbeing:break_reminder_minutes":-5})"))
                     .breakReminderMinutes,
                 std::optional<int>{0});
    }

    void preferencesWithoutTheKeyLeaveItAbsentNotOff()
    {
        // A plain Mastodon: the key's absence is what sends the choice to
        // the device, so it must not decode as 0 or as the default.
        const auto mastodon = Preferences::fromJson(obj(R"({
            "posting:default:visibility":"public","reading:expand:media":"default"})"));
        QVERIFY(!mastodon.breakReminderMinutes.has_value());
        QVERIFY(!Preferences::fromJson(obj(R"({"wellbeing:break_reminder_minutes":null})"))
                     .breakReminderMinutes.has_value());
        QVERIFY(!Preferences::fromJson(obj(R"({"wellbeing:break_reminder_minutes":"45"})"))
                     .breakReminderMinutes.has_value());
    }

    void theBreakReminderRouteAnswersWithMinutes()
    {
        QCOMPARE(readBreakReminderAnswer(obj(R"({"minutes":90})")), std::optional<int>{90});
        QVERIFY(!readBreakReminderAnswer(obj(R"({"error":"nope"})")).has_value());
    }

    void serverLimitsRoundTripThroughJson()
    {
        ServerLimits l;
        l.maxCharacters = 5000;
        l.videoSizeLimit = 2147483648LL;
        l.supportedMimeTypes = {QStringLiteral("image/png")};
        const ServerLimits back = ServerLimits::fromJson(l.toJson());
        QCOMPARE(back.maxCharacters, 5000);
        QCOMPARE(back.videoSizeLimit, 2147483648LL);
        QCOMPARE(back.supportedMimeTypes, l.supportedMimeTypes);
    }

    // ---- Capabilities ---------------------------------------------------

    void capabilitiesRoundTripAndDefaultToAbsent()
    {
        ServerCapabilities c;
        // The governing rule: unknown means absent.
        QVERIFY(!c.onlyVideoFilter);
        QVERIFY(!c.onlyShortFilter);
        QVERIFY(!c.stories);
        QVERIFY(!c.supportsMode(FeedMode::News));   // hidden, not broken
        QVERIFY(c.supportsMode(FeedMode::Video));   // degrades to client-side

        c.softwareName = QStringLiteral("Nextcloud Social");
        c.onlyVideoFilter = true;
        c.onlyShortFilter = true;
        c.streamingUrl = QUrl(QStringLiteral("wss://e.example"));
        c.translationLanguages.insert(QStringLiteral("en"), {QStringLiteral("de")});
        QVERIFY(c.isNextcloudSocial());

        const ServerCapabilities back = ServerCapabilities::fromJson(c.toJson());
        QVERIFY(back.onlyVideoFilter);
        QVERIFY(back.onlyShortFilter);
        QCOMPARE(back.streamingUrl->toString(), QStringLiteral("wss://e.example"));
        QCOMPARE(back.translationLanguages.value(QStringLiteral("en")),
                 QStringList{QStringLiteral("de")});
    }

    void onlyExplicitShortCapabilityIsTrusted()
    {
        QVERIFY(!ServerCapabilities::advertisesShortFilter(obj(R"({"features":{"shorts":true}})")));
        QVERIFY(!ServerCapabilities::advertisesShortFilter(obj(R"({"features":{"shorts":false},"limits":{"short_max_duration":180,"short_max_aspect_ratio":1}})")));
        QVERIFY(ServerCapabilities::advertisesShortFilter(obj(R"({"features":{"shorts":true},"limits":{"short_max_duration":180,"short_max_aspect_ratio":1}})")));
    }

    // ---- Filters: 04 §6 -------------------------------------------------

    void filterMatchingHonoursWholeWord()
    {
        auto f = FilterV2::fromJson(obj(R"({
            "id":"1","title":"spoilers","filter_action":"hide",
            "context":["home","public"],
            "keywords":[{"id":"1","keyword":"cat","whole_word":true}]})"));
        QVERIFY(f.has_value());
        QCOMPARE(f->action, FilterAction::Hide);
        QVERIFY(f->appliesIn(FilterContext::HomeTimeline));
        QVERIFY(!f->appliesIn(FilterContext::Thread));
        QVERIFY(f->matches(QStringLiteral("look at that cat")));
        QVERIFY(!f->matches(QStringLiteral("concatenate")));   // whole word
    }

    void filterSubstringMatchesInsideWords()
    {
        auto f = FilterV2::fromJson(obj(R"({
            "id":"1","title":"t","filter_action":"warn","context":["home"],
            "keywords":[{"id":"1","keyword":"cat","whole_word":false}]})"));
        QVERIFY(f->matches(QStringLiteral("concatenate")));
    }

    void expiredFiltersAreRecognised()
    {
        const QDateTime now = QDateTime::currentDateTimeUtc();
        auto f = FilterV2::fromJson(obj(R"({
            "id":"1","title":"t","filter_action":"hide","context":["home"],
            "expires_at":"2020-01-01T00:00:00Z","keywords":[]})"));
        QVERIFY(f->isExpired(now));

        auto noExpiry = FilterV2::fromJson(obj(R"({
            "id":"2","title":"t","filter_action":"hide","context":["home"],
            "expires_at":null,"keywords":[]})"));
        QVERIFY(!noExpiry->isExpired(now));
    }

    // ---- Nextcloud extensions -------------------------------------------

    void watchPositionMirrorsTheServersForgettingRules()
    {
        WatchPosition w;
        w.duration = 100;

        w.position = 5;    // under 10 s watched: the server drops it
        QVERIFY(!w.isContinuable());

        w.position = 50;
        QVERIFY(w.isContinuable());
        QCOMPARE(w.fraction(), 0.5);

        w.position = 96;   // past 95 %: forgotten
        QVERIFY(!w.isContinuable());
    }

    void storyExpiryIsCappedAtTwentyFourHours()
    {
        const QDateTime created = QDateTime::currentDateTimeUtc();
        Story s;
        s.createdAt = created;
        // A server offering 48 hours does not get to keep it that long.
        s.expiresAt = created.addSecs(48 * 60 * 60);
        QCOMPARE(s.effectiveExpiry(), created.addSecs(Story::kMaxLifetimeSeconds));

        s.expiresAt = created.addSecs(3600);
        QCOMPARE(s.effectiveExpiry(), created.addSecs(3600));
        QVERIFY(!s.isExpired(created));
        QVERIFY(s.isExpired(created.addSecs(7200)));
    }

    void storyDurationIsClampedToTheServersBounds()
    {
        const auto tooLong = Story::fromJson(obj(
            R"({"id":"1","media_url":"https:\/\/e/s.jpg","duration":99,
                "account":{"id":"1","username":"a","acct":"a"}})"));
        QCOMPARE(tooLong->durationSeconds, Story::kMaxDuration);

        const auto tooShort = Story::fromJson(obj(
            R"({"id":"2","media_url":"https:\/\/e/s.jpg","duration":1,
                "account":{"id":"1","username":"a","acct":"a"}})"));
        QCOMPARE(tooShort->durationSeconds, Story::kMinDuration);
    }

    // ---- Grouped notifications: 05 §7 -----------------------------------

    void groupedNotificationsResolveOutOfBandAccounts()
    {
        QHash<QString, Account> accounts;
        accounts.insert(QStringLiteral("1"), *Account::fromJson(obj(kMinimalAccount)));
        accounts.insert(QStringLiteral("2"), *Account::fromJson(
            obj(R"({"id":"2","username":"bob","acct":"bob"})")));

        const auto n = Notification::fromGroupedJson(
            obj(R"({"group_key":"favourite-99","type":"favourite",
                    "notifications_count":36,
                    "sample_account_ids":["1","2"]})"),
            accounts, {});
        QVERIFY(n.has_value());
        QVERIFY(n->isGroup);
        QCOMPARE(n->groupCount, 36);
        QCOMPARE(n->sampleAccounts.size(), 2);
        QVERIFY(n->groupable());
    }

    void notificationsAboutNoPostSayWhatHappened()
    {
        const auto warned = Notification::fromJson(obj(
            R"({"id":"7","type":"moderation_warning","moderation_warning":{"id":3,"action":"silence",
                "text":"Please stop","appeal":{"text":"No","state":"pending"}}})"));
        QCOMPARE(warned->warning->id, QStringLiteral("3"));
        QCOMPARE(warned->warning->action, QStringLiteral("silence"));
        QCOMPARE(warned->warning->appealState, QStringLiteral("pending"));
        const auto severed = Notification::fromGroupedJson(obj(
            R"({"group_key":"ungrouped-8","type":"severed_relationships","event":{"id":"1",
                "type":"domain_block","target_name":"gone.example","followers_count":2,"following_count":5}})"),
            {}, {});
        QCOMPARE(severed->severance->targetName, QStringLiteral("gone.example"));
        QCOMPARE(severed->severance->followingLost, 5);
        const auto old = Notification::fromJson(obj(
            R"({"id":"9","type":"severed_relationships","event":{"relationships_count":4}})"));
        QCOMPARE(old->severance->followingLost, 4);
        const auto reported = Notification::fromJson(obj(
            R"({"id":"10","type":"admin.report","report":{"id":"5","comment":"Spam",
                "target_account":{"id":"2","username":"bob","acct":"bob","display_name":"Bob"}}})"));
        QCOMPARE(reported->report->targetName, QStringLiteral("Bob"));
        QCOMPARE(Notification::fromJson(obj(R"({"id":"11","type":"annual_report","annual_report":{"year":"2026"}})"))->year, 2026);
        // Nextcloud Social names the kind and nothing more.
        QVERIFY(!Notification::fromJson(obj(R"({"id":"12","type":"moderation_warning"})"))->warning);
    }

    void groupedNotificationsCarryTheirPagingIds()
    {
        // G15, G68 — the marker is set to most_recent_notification_id (a
        // number on Mastodon), the next page asked for below page_min_id.
        const auto n = Notification::fromGroupedJson(
            obj(R"({"group_key":"favourite-99","type":"favourite",
                    "most_recent_notification_id":120,"page_min_id":"101"})"),
            {}, {});
        QCOMPARE(n->newestId, QStringLiteral("120"));
        QCOMPARE(n->oldestId, QStringLiteral("101"));
        const auto v1 = Notification::fromJson(obj(R"({"id":"7","type":"mention"})"));
        QCOMPARE(v1->newestId, QStringLiteral("7"));
        QCOMPARE(v1->oldestId, QStringLiteral("7"));
    }

    void timelinesAccessIsRead()
    {
        // G12 — Mastodon 4.4 says who may read Local and Global.
        const auto i = Instance::fromJsonV2(obj(
            R"({"domain":"e.example","configuration":{"timelines_access":
                {"live_feeds":{"local":"authenticated","remote":"disabled"}}}})"));
        QCOMPARE(i->localFeedAccess, QStringLiteral("authenticated"));
        QCOMPARE(i->remoteFeedAccess, QStringLiteral("disabled"));
        const auto caps = ServerCapabilities::fromInstance(*i, QUrl(QStringLiteral("https://e/")));
        QVERIFY(caps.feedSourceAvailable(QStringLiteral("local"), true));
        QVERIFY(!caps.feedSourceAvailable(QStringLiteral("local"), false));
        QVERIFY(!caps.feedSourceAvailable(QStringLiteral("federated"), true));
        QVERIFY(!caps.feedSourceAvailable(QStringLiteral("home"), false));
        // Nextcloud Social and older servers say nothing: both are public.
        const auto plain = Instance::fromJsonV2(obj(R"({"domain":"e.example"})"));
        const auto open = ServerCapabilities::fromInstance(*plain, QUrl(QStringLiteral("https://e/")));
        QVERIFY(open.feedSourceAvailable(QStringLiteral("local"), false));
        QVERIFY(open.feedSourceAvailable(QStringLiteral("federated"), false));
    }

    void announcementsDecode()
    {
        // G17
        const auto a = Announcement::fromJson(obj(
            R"({"id":"3","content":"<p>Hi</p>","read":true,"all_day":false,
                "ends_at":"2026-12-20T10:00:00.000Z",
                "reactions":[{"name":"blobcat","count":2,"me":true,
                              "url":"https:\/\/e\/b.png"},{"name":"","count":1}]})"));
        QVERIFY(a.has_value());
        QVERIFY(a->read);
        QVERIFY(a->endsAt.has_value());
        QCOMPARE(a->reactions.size(), 1);   // a nameless one is dropped
        QVERIFY(a->reactions.front().me);
        QVERIFY(a->reactions.front().url.has_value());
        QVERIFY(!Announcement::fromJson(obj(R"({"content":"x"})")).has_value());
    }

    void mentionsAndPollsNeverGroup()
    {
        Notification n;
        for (const auto k : {NotificationKind::Mention, NotificationKind::Poll,
                             NotificationKind::Update,
                             NotificationKind::ModerationWarning}) {
            n.kind = k;
            QVERIFY2(!n.groupable(), qPrintable(notificationKindToString(k)));
        }
        n.kind = NotificationKind::Favourite;
        QVERIFY(n.groupable());
    }
};

QTEST_GUILESS_MAIN(TestDecoding)
#include "tst_Decoding.moc"
