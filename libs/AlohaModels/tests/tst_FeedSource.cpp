// SPDX-License-Identifier: GPL-3.0-or-later
// 06 §2 — each mode sources correctly on a server with the narrowing filters
// and on one without, and the two video modes never show the same clip twice.

#include <QTest>

#include "aloha/models/FeedSource.h"

using namespace aloha::models;

namespace {

ServerCapabilities nextcloud()
{
    ServerCapabilities c;
    c.softwareName    = QStringLiteral("nextcloud social");
    c.onlyMediaFilter = true;
    c.onlyVideoFilter = true;
    c.onlyNewsFilter  = true;
    return c;
}

ServerCapabilities mastodon()
{
    ServerCapabilities c;
    c.softwareName = QStringLiteral("mastodon");
    return c;
}

MediaAttachment attachment(AttachmentKind kind, int w = 0, int h = 0,
                           double duration = 0)
{
    MediaAttachment a;
    a.id = QStringLiteral("m");
    a.kind = kind;
    a.kindRaw = attachmentKindToString(kind);
    if (w > 0) { a.original.width = w; }
    if (h > 0) { a.original.height = h; }
    if (duration > 0) { a.original.duration = duration; }
    return a;
}

Status statusWith(QList<MediaAttachment> attachments)
{
    Status s;
    s.id = QStringLiteral("1");
    s.attachments = std::move(attachments);
    s.account.acct = QStringLiteral("alice");
    return s;
}

}  // namespace

class TestFeedSource : public QObject {
    Q_OBJECT

private slots:
    // ---- Where the server can narrow, the client does not ---------------

    void nextcloudNarrowsServerSide()
    {
        QVERIFY(FeedSource::serverNarrows(FeedMode::Photos, nextcloud()));
        QVERIFY(FeedSource::serverNarrows(FeedMode::Video, nextcloud()));
        QVERIFY(FeedSource::serverNarrows(FeedMode::News, nextcloud()));
        // Old Aloha servers still need local classification.
        QVERIFY(!FeedSource::serverNarrows(FeedMode::Shorts, nextcloud()));
        auto caps = nextcloud();
        caps.onlyShortFilter = true;
        QVERIFY(FeedSource::serverNarrows(FeedMode::Shorts, caps));
        QCOMPARE(FeedSource::overFetchFactor(FeedMode::Shorts, caps), 1);
    }

    void mastodonNarrowsNothing()
    {
        for (const FeedMode m : {FeedMode::Photos, FeedMode::Video,
                                 FeedMode::Shorts, FeedMode::Audio}) {
            QVERIFY(!FeedSource::serverNarrows(m, mastodon()));
        }
    }

    void overFetchIsOneWhereTheServerNarrows()
    {
        QCOMPARE(FeedSource::overFetchFactor(FeedMode::Photos, nextcloud()), 1);
        QCOMPARE(FeedSource::overFetchFactor(FeedMode::Video, nextcloud()), 1);
    }

    void overFetchFollowsTheTable()
    {
        // 06 §2 — ×3 photos, ×5 video, ×8 shorts.
        QCOMPARE(FeedSource::overFetchFactor(FeedMode::Photos, mastodon()), 3);
        QCOMPARE(FeedSource::overFetchFactor(FeedMode::Video, mastodon()), 5);
        QCOMPARE(FeedSource::overFetchFactor(FeedMode::Shorts, mastodon()), 8);
        // only_video narrows the fetch, so Shorts needs less over-fetching.
        QCOMPARE(FeedSource::overFetchFactor(FeedMode::Shorts, nextcloud()), 3);
    }

    void overFetchIsBounded()
    {
        // The loop can never run away: at most five upstream pages per
        // user-visible page.
        QCOMPARE(FeedSource::kMaxUpstreamPages, 5);
    }

    // ---- 06 §9 rule 3 — hidden, not broken ------------------------------

    void newsIsHiddenWhereTheServerCannotNarrow()
    {
        QVERIFY(FeedSource::isAvailable(FeedMode::News, nextcloud()));
        QVERIFY(!FeedSource::isAvailable(FeedMode::News, mastodon()));
    }

    void everyOtherModeIsAvailableEverywhere()
    {
        for (const FeedMode m : {FeedMode::Home, FeedMode::Photos, FeedMode::Video,
                                 FeedMode::Shorts, FeedMode::Audio}) {
            QVERIFY(FeedSource::isAvailable(m, mastodon()));
        }
    }

    void sparsenessIsAnnouncedOnlyWhereItApplies()
    {
        QVERIFY(FeedSource::resultsMayBeSparse(FeedMode::Photos, mastodon()));
        QVERIFY(!FeedSource::resultsMayBeSparse(FeedMode::Photos, nextcloud()));
        QVERIFY(!FeedSource::resultsMayBeSparse(FeedMode::Home, mastodon()));
    }

    // ---- Client-side classification -------------------------------------

    void photosWantsEveryAttachmentToBeAnImage()
    {
        QVERIFY(FeedSource::matches(FeedMode::Photos,
                                    statusWith({attachment(AttachmentKind::Image)})));
        QVERIFY(FeedSource::matches(FeedMode::Photos,
                                    statusWith({attachment(AttachmentKind::Image),
                                                attachment(AttachmentKind::Image)})));
        // A post mixing a photograph and a video is a video post.
        QVERIFY(!FeedSource::matches(FeedMode::Photos,
                                     statusWith({attachment(AttachmentKind::Image),
                                                 attachment(AttachmentKind::Video)})));
        QVERIFY(!FeedSource::matches(FeedMode::Photos, statusWith({})));
    }

    void videoAndShortsNeverClaimTheSameClip()
    {
        // Portrait, 24 s: a short, so Video must not also show it.
        const Status shortClip =
            statusWith({attachment(AttachmentKind::Video, 720, 1280, 24)});
        QVERIFY(FeedSource::matches(FeedMode::Shorts, shortClip));
        QVERIFY(!FeedSource::matches(FeedMode::Video, shortClip));

        // Landscape, 20 minutes: a video, and not a short.
        const Status longClip =
            statusWith({attachment(AttachmentKind::Video, 1920, 1080, 1200)});
        QVERIFY(FeedSource::matches(FeedMode::Video, longClip));
        QVERIFY(!FeedSource::matches(FeedMode::Shorts, longClip));
    }

    void audioMatchesAnAudioAttachmentEvenBesideACover()
    {
        QVERIFY(FeedSource::matches(FeedMode::Audio,
                                    statusWith({attachment(AttachmentKind::Audio)})));
        QVERIFY(FeedSource::matches(FeedMode::Audio,
                                    statusWith({attachment(AttachmentKind::Audio),
                                                attachment(AttachmentKind::Image)})));
        QVERIFY(!FeedSource::matches(FeedMode::Audio,
                                     statusWith({attachment(AttachmentKind::Image)})));
    }

    void homeMatchesEverything()
    {
        QVERIFY(FeedSource::matches(FeedMode::Home, statusWith({})));
        QVERIFY(FeedSource::matches(FeedMode::Home,
                                    statusWith({attachment(AttachmentKind::Video)})));
    }

    void matchingLooksThroughABoost()
    {
        // 06 §9 rule 1 — a boost shows the boosted post, so the mode decision
        // is about what is displayed.
        Status inner = statusWith({attachment(AttachmentKind::Image)});
        Status boost = statusWith({});
        boost.reblog = std::make_shared<const Status>(inner);
        QVERIFY(FeedSource::matches(FeedMode::Photos, boost));
    }

    // ---- Cache keys ------------------------------------------------------

    void eachModeOwnsItsOwnTimelineKey()
    {
        // 06 §1 — its own timeline key and cache, so one mode's paging never
        // disturbs another's.
        QCOMPARE(FeedSource::timelineKey(FeedMode::Home, QStringLiteral("home")),
                 QStringLiteral("home"));
        QCOMPARE(FeedSource::timelineKey(FeedMode::Video, QStringLiteral("public")),
                 QStringLiteral("mode:video:public"));
        QVERIFY(FeedSource::timelineKey(FeedMode::Photos, QStringLiteral("home"))
                != FeedSource::timelineKey(FeedMode::Shorts, QStringLiteral("home")));
    }
};

QTEST_MAIN(TestFeedSource)
#include "tst_FeedSource.moc"
