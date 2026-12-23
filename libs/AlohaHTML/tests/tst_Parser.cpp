// SPDX-License-Identifier: GPL-3.0-or-later
// 12 §2 — a corpus of real status HTML: mentions, hashtags, custom emoji,
// nested formatting, malformed tags, entity edge cases, and a 50 KB
// pathological input with a time bound.
//
// URLs below are written as ordinary escaped string literals rather than raw
// strings: moc mis-lexes "//" inside a raw string literal as a comment start
// and silently drops the enclosing class. See 12 §2.

#include <QTest>
#include <QElapsedTimer>

#include "aloha/html/Parser.h"

using namespace aloha::html;
using namespace aloha::models;

namespace {

Mention mention(const QString& id, const QString& acct, const QString& url)
{
    Mention m;
    m.id = id;
    m.acct = acct;
    m.username = acct.section(u'@', 0, 0);
    m.url = QUrl(url);
    return m;
}

Tag tag(const QString& name, const QString& url)
{
    Tag t;
    t.name = name;
    t.url = QUrl(url);
    return t;
}

CustomEmoji emoji(const QString& code, const QString& url, const QString& stat)
{
    CustomEmoji e;
    e.shortcode = code;
    e.url = QUrl(url);
    e.staticUrl = QUrl(stat.isEmpty() ? url : stat);
    return e;
}

}  // namespace

class TestParser : public QObject {
    Q_OBJECT

private slots:
    // ---- Entities -------------------------------------------------------

    void decodesNamedEntities()
    {
        QCOMPARE(Parser::decodeEntities(u"a &amp; b"), QStringLiteral("a & b"));
        QCOMPARE(Parser::decodeEntities(u"&lt;tag&gt;"), QStringLiteral("<tag>"));
        QCOMPARE(Parser::decodeEntities(u"&quot;q&quot;"), QStringLiteral("\"q\""));
        QCOMPARE(Parser::decodeEntities(u"caf&eacute;"), QStringLiteral("caf&eacute;"));
        QCOMPARE(Parser::decodeEntities(u"a&hellip;"), QStringLiteral("a…"));
    }

    void decodesNumericEntitiesIncludingAstral()
    {
        QCOMPARE(Parser::decodeEntities(u"&#65;"), QStringLiteral("A"));
        QCOMPARE(Parser::decodeEntities(u"&#x41;"), QStringLiteral("A"));
        QCOMPARE(Parser::decodeEntities(u"&#X41;"), QStringLiteral("A"));
        // Beyond the BMP: must become a surrogate pair, not a broken QChar.
        const QString rocket = Parser::decodeEntities(u"&#128640;");
        QCOMPARE(rocket.size(), 2);
        QVERIFY(rocket.at(0).isHighSurrogate());
    }

    void malformedEntitiesSurviveAsLiterals()
    {
        // Real status text contains bare ampersands.
        QCOMPARE(Parser::decodeEntities(u"Tom & Jerry"), QStringLiteral("Tom & Jerry"));
        QCOMPARE(Parser::decodeEntities(u"a &notanentity; b"),
                 QStringLiteral("a &notanentity; b"));
        QCOMPARE(Parser::decodeEntities(u"&"), QStringLiteral("&"));
        QCOMPARE(Parser::decodeEntities(u"&#;"), QStringLiteral("&#;"));
        QCOMPARE(Parser::decodeEntities(u"&#xZZ;"), QStringLiteral("&#xZZ;"));
        // A surrogate code point is rejected rather than emitted.
        QCOMPARE(Parser::decodeEntities(u"&#xD800;"), QStringLiteral("&#xD800;"));
    }

    // ---- Structure ------------------------------------------------------

    void paragraphsBecomeLineBreaks()
    {
        const RichText r = Parser::parse(QStringLiteral("<p>one</p><p>two</p>"));
        QCOMPARE(r.plain, QStringLiteral("one\n\ntwo"));
        QVERIFY(r.styled.contains(QLatin1String("<br>")));
    }

    void leadingAndTrailingBreaksAreSwallowed()
    {
        QCOMPARE(Parser::parse(QStringLiteral("<p></p><p>x</p>")).plain,
                 QStringLiteral("x"));
        QCOMPARE(Parser::parse(QStringLiteral("<p>x</p><br><br>")).plain,
                 QStringLiteral("x"));
    }

    void inlineFormattingMapsToTheStyledTextSubset()
    {
        const RichText r = Parser::parse(
            QStringLiteral("<p><strong>bold</strong> <em>it</em> <del>gone</del></p>"));
        QCOMPARE(r.plain, QStringLiteral("bold it gone"));
        QVERIFY(r.styled.contains(QLatin1String("<b>bold</b>")));
        QVERIFY(r.styled.contains(QLatin1String("<i>it</i>")));
        QVERIFY(r.styled.contains(QLatin1String("<s>gone</s>")));
        // Never the slow path.
        QVERIFY(!r.styled.contains(QLatin1String("<div")));
    }

    void nestedFormattingSurvives()
    {
        const RichText r = Parser::parse(
            QStringLiteral("<p><b>a <i>b <s>c</s></i></b></p>"));
        QCOMPARE(r.plain, QStringLiteral("a b c"));
        QVERIFY(r.styled.contains(QLatin1String("<b>a <i>b <s>c</s></i></b>")));
    }

    void codeBecomesAMonospaceRun()
    {
        const RichText r = Parser::parse(QStringLiteral("<p>run <code>ls -l</code></p>"));
        QCOMPARE(r.plain, QStringLiteral("run ls -l"));
        QVERIFY(r.styled.contains(QLatin1String("<font face=\"monospace\">")));
    }

    void listsGetHandDrawnMarkers()
    {
        const RichText r = Parser::parse(
            QStringLiteral("<ul><li>one</li><li>two</li></ul>"));
        QVERIFY(r.plain.contains(QStringLiteral("• one")));
        QVERIFY(r.plain.contains(QStringLiteral("• two")));

        const RichText ordered = Parser::parse(
            QStringLiteral("<ol><li>first</li><li>second</li></ol>"));
        QVERIFY(ordered.plain.contains(QStringLiteral("1. first")));
        QVERIFY(ordered.plain.contains(QStringLiteral("2. second")));
    }

    void unknownElementsAreStrippedToTheirText()
    {
        const RichText r = Parser::parse(
            QStringLiteral("<p>a <marquee>b</marquee> <table><tr><td>c</td></tr></table></p>"));
        QVERIFY(r.plain.contains(u'a'));
        QVERIFY(r.plain.contains(u'b'));
        QVERIFY(r.plain.contains(u'c'));
        QVERIFY(!r.styled.contains(QLatin1String("marquee")));
    }

    void scriptContentIsNotExecutableMarkupInTheOutput()
    {
        const RichText r = Parser::parse(
            QStringLiteral("<p>hi</p><script>alert(1)</script>"));
        // The tag is dropped; whatever text it held is escaped, so nothing
        // the server sends can inject markup into the styled output.
        QVERIFY(!r.styled.contains(QLatin1String("<script")));
    }

    void entitiesAreDecodedOnceAndReEscapedOnce()
    {
        // The server sends &amp; for a literal "&". The parser decodes it, and
        // the styled output re-escapes it exactly once so Qt's StyledText
        // parser decodes it back. Getting this wrong in either direction
        // shows "&amp;" to the reader, which is what a double-encoded post
        // from a cross-poster looks like — and is genuinely the server's
        // content, not this bug.
        const RichText r = Parser::parse(
            QStringLiteral("<p>Holborn &amp; St Pancras</p>"));
        QCOMPARE(r.plain, QStringLiteral("Holborn & St Pancras"));
        QCOMPARE(r.styled, QStringLiteral("Holborn &amp; St Pancras"));

        // A genuinely double-encoded post survives as what the poster wrote.
        const RichText doubled = Parser::parse(
            QStringLiteral("<p>Holborn &amp;amp; St Pancras</p>"));
        QCOMPARE(doubled.plain, QStringLiteral("Holborn &amp; St Pancras"));
        QCOMPARE(doubled.styled, QStringLiteral("Holborn &amp;amp; St Pancras"));

        // Angle brackets likewise round-trip exactly once.
        const RichText angles = Parser::parse(QStringLiteral("<p>a &lt; b &gt; c</p>"));
        QCOMPARE(angles.plain, QStringLiteral("a < b > c"));
        QCOMPARE(angles.styled, QStringLiteral("a &lt; b &gt; c"));
    }

    void textIsEscapedIntoTheStyledOutput()
    {
        const RichText r = Parser::parse(QStringLiteral("<p>&lt;b&gt;not bold&lt;/b&gt;</p>"));
        QCOMPARE(r.plain, QStringLiteral("<b>not bold</b>"));
        QVERIFY(r.styled.contains(QLatin1String("&lt;b&gt;")));
        QVERIFY(!r.styled.contains(QLatin1String("<b>")));
    }

    // ---- Malformed markup -----------------------------------------------

    void malformedTagsDoNotLoseContent()
    {
        QVERIFY(Parser::parse(QStringLiteral("a < b")).plain.contains(u'b'));
        QVERIFY(Parser::parse(QStringLiteral("<p>unclosed")).plain.contains(
            QStringLiteral("unclosed")));
        QVERIFY(Parser::parse(QStringLiteral("<<>>text")).plain.contains(
            QStringLiteral("text")));
        // A tag that runs off the end is a truncated document, not prose:
        // the fragment is dropped rather than rendered as "x</p".
        QCOMPARE(Parser::parse(QStringLiteral("<p>x</p")).plain, QStringLiteral("x"));
    }

    void commentsAreSkipped()
    {
        QCOMPARE(Parser::parse(QStringLiteral("<p>a<!-- hidden -->b</p>")).plain,
                 QStringLiteral("ab"));
        // An unterminated comment swallows the rest rather than looping.
        QCOMPARE(Parser::parse(QStringLiteral("a<!-- x")).plain, QStringLiteral("a"));
    }

    void emptyInputIsEmptyOutput()
    {
        QVERIFY(Parser::parse(QString()).isEmpty());
        QVERIFY(Parser::parse(QStringLiteral("<p></p>")).isEmpty());
    }

    // ---- Links ----------------------------------------------------------

    void plainLinksBecomeIndexedHrefs()
    {
        const RichText r = Parser::parse(QStringLiteral(
            "<p><a href=\"https://example.org/a\">link</a></p>"));
        QCOMPARE(r.links.size(), 1);
        QCOMPARE(r.links[0].kind, LinkKind::Url);
        QCOMPARE(r.links[0].url.toString(), QStringLiteral("https://example.org/a"));
        QVERIFY(r.styled.contains(QLatin1String(R"(<a href="aloha:0">)")));
        // Resolution is a lookup, never a parse.
        const LinkTarget* t = r.resolve(QStringLiteral("aloha:0"));
        QVERIFY(t != nullptr);
        QCOMPARE(t->kind, LinkKind::Url);
        QVERIFY(r.resolve(QStringLiteral("aloha:9")) == nullptr);
        QVERIFY(r.resolve(QStringLiteral("https:")) == nullptr);
    }

    void mentionsResolveAgainstTheStatusMentions()
    {
        Parser::Context ctx;
        ctx.mentions = {mention(QStringLiteral("42"), QStringLiteral("bob@remote.example"),
                                QStringLiteral("https://remote.example/@bob"))};
        const RichText r = Parser::parse(QStringLiteral(
            "<p><a href=\"https://remote.example/@bob\" class=\"u-url mention\">"
            "@bob</a></p>"), ctx);
        QCOMPARE(r.links.size(), 1);
        QCOMPARE(r.links[0].kind, LinkKind::Mention);
        QCOMPARE(r.links[0].accountId, QStringLiteral("42"));
        QCOMPARE(r.links[0].acct, QStringLiteral("bob@remote.example"));
    }

    void anUnresolvedMentionStillLinksSomewhere()
    {
        const RichText r = Parser::parse(QStringLiteral(
            "<p><a href=\"https://x.example/@nobody\" class=\"mention\">@nobody</a></p>"));
        QCOMPARE(r.links.size(), 1);
        QCOMPARE(r.links[0].kind, LinkKind::Mention);
        QVERIFY(r.links[0].accountId.isEmpty());
        // Falls back to opening the profile URL rather than doing nothing.
        QCOMPARE(r.links[0].url.toString(), QStringLiteral("https://x.example/@nobody"));
    }

    void hashtagsTakeTheirNameFromTheLinkText()
    {
        Parser::Context ctx;
        ctx.tags = {tag(QStringLiteral("NextCloud"),
                        QStringLiteral("https://e.example/tags/nextcloud"))};
        const RichText r = Parser::parse(QStringLiteral(
            "<p><a href=\"https://e.example/tags/nextcloud\" class=\"mention hashtag\">"
            "#<span>NextCloud</span></a></p>"), ctx);
        QCOMPARE(r.links.size(), 1);
        // "mention hashtag" is Mastodon's own class pairing for a hashtag.
        QCOMPARE(r.links[0].kind, LinkKind::Hashtag);
        QCOMPARE(r.links[0].tag, QStringLiteral("nextcloud"));
        QCOMPARE(r.plain, QStringLiteral("#NextCloud"));
    }

    void hashtagsNormaliseToLowercaseWithoutTheHash()
    {
        const RichText r = Parser::parse(QStringLiteral(
            "<p><a href=\"https://e.example/tags/qt\" class=\"hashtag\">#Qt</a></p>"));
        QCOMPARE(r.links.size(), 1);
        QCOMPARE(r.links[0].kind, LinkKind::Hashtag);
        QCOMPARE(r.links[0].tag, QStringLiteral("qt"));
    }

    void hashtagClassificationFallsBackToTheUrlShape()
    {
        const RichText r = Parser::parse(QStringLiteral(
            "<p><a href=\"https://e.example/tags/thing\">#thing</a></p>"));
        QCOMPARE(r.links[0].kind, LinkKind::Hashtag);
    }

    // ---- What a link shows against where it goes ------------------------

    void aMentionThatNamesSomeoneElseIsOnlyAWebLink()
    {
        // The text says bob, the address and the class say alice.
        Parser::Context ctx;
        ctx.mentions = {mention(QStringLiteral("7"), QStringLiteral("alice@evil.test"),
                                QStringLiteral("https://evil.test/@alice"))};
        const RichText r = Parser::parse(QStringLiteral(
            "<p><a href=\"https://evil.test/@alice\" class=\"u-url mention\">"
            "@bob@trusted.test</a></p>"), ctx);
        QCOMPARE(r.links.size(), 1);
        QCOMPARE(r.links[0].kind, LinkKind::Url);
        QVERIFY(r.links[0].accountId.isEmpty());
        QCOMPARE(r.links[0].url.toString(), QStringLiteral("https://evil.test/@alice"));
        // The real host is spelled out next to the claim, inside the link.
        QCOMPARE(r.plain, QStringLiteral("@bob@trusted.test (evil.test)"));
        QVERIFY(r.styled.endsWith(QLatin1String("(evil.test)</a>")));
    }

    void honestMentionsStayMentions()
    {
        Parser::Context ctx;
        ctx.mentions = {mention(QStringLiteral("9"), QStringLiteral("carol@example.test"),
                                QStringLiteral("https://social.example.test/users/carol"))};
        const RichText misskey = Parser::parse(QStringLiteral(
            "<p><a href=\"https://social.example.test/users/carol\" class=\"u-url mention\">"
            "@carol@example.test</a></p>"), ctx);
        QCOMPARE(misskey.links[0].kind, LinkKind::Mention);
        QCOMPARE(misskey.links[0].accountId, QStringLiteral("9"));
        QCOMPARE(misskey.plain, QStringLiteral("@carol@example.test"));

        const RichText mastodon = Parser::parse(QStringLiteral(
            "<p><a href=\"https://social.example.test/@carol\" class=\"u-url mention\">"
            "@<span>carol</span></a></p>"), ctx);
        QCOMPARE(mastodon.links[0].kind, LinkKind::Mention);
    }

    void aMentionTheServerDidNotListIsStillFoundByItsHandle()
    {
        const RichText r = Parser::parse(QStringLiteral(
            "<p><a href=\"https://x.example/users/nobody\" class=\"mention\">@nobody</a></p>"));
        QCOMPARE(r.links[0].kind, LinkKind::Mention);
        QCOMPARE(r.links[0].acct, QStringLiteral("nobody@x.example"));
    }

    void aLinkShowingAnotherAddressSaysWhereItGoes()
    {
        const RichText r = Parser::parse(QStringLiteral(
            "<p>Log in at <a href=\"https://evil.test/login\">https://bank.example/login</a></p>"));
        QCOMPARE(r.plain, QStringLiteral("Log in at https://bank.example/login (evil.test)"));
        // Never closed: checked all the same.
        QCOMPARE(Parser::parse(QStringLiteral(
                     "<a href=\"https://evil.test/\">bank.example")).plain,
                 QStringLiteral("bank.example (evil.test)"));
    }

    void honestLinksGainNothing()
    {
        QCOMPARE(Parser::parse(QStringLiteral(
                     "<p><a href=\"https://www.example.com/a/long/path\">"
                     "<span class=\"invisible\">https://www.</span>"
                     "<span class=\"ellipsis\">example.com/a/lo</span>"
                     "<span class=\"invisible\">ng/path</span></a></p>")).plain,
                 QStringLiteral("https://www.example.com/a/long/path"));
        QCOMPARE(Parser::parse(QStringLiteral(
                     "<p><a href=\"https://evil.test/x\">this article</a></p>")).plain,
                 QStringLiteral("this article"));
    }

    void aLinkInsideALinkIsPartOfTheOuterOne()
    {
        const RichText r = Parser::parse(QStringLiteral(
            "<a href=\"https://a.test/\">one <a href=\"https://b.test/\">two</a> three</a> four"));
        QCOMPARE(r.links.size(), 1);
        QCOMPARE(r.styled.count(QLatin1String("<a ")), 1);
        QCOMPARE(r.styled.count(QLatin1String("</a>")), 1);
        QVERIFY(r.styled.endsWith(QLatin1String("three</a> four")));
    }

    void invisibleReorderingIsTakenOut()
    {
        const RichText r = Parser::parse(QStringLiteral(
            "<p>a&#x202E;b <a href=\"https://evil.test/\">&#x202E;moc.live&#x2066;&#x200F;</a></p>"));
        for (const char16_t c : {0x202E, 0x2066, 0x200F}) {
            QVERIFY(!r.plain.contains(QChar(c)));
            QVERIFY(!r.styled.contains(QChar(c)));
        }
        QVERIFY(r.plain.startsWith(QLatin1String("ab moc.live")));
        // An isolate in ordinary text is somebody's right-to-left writing.
        QVERIFY(Parser::parse(QStringLiteral("<p>&#x2067;x&#x2069;</p>")).plain
                    .contains(QChar(0x2067)));
    }

    void aTextOutsideAPostCarriesItsAddresses()
    {
        const RichText r = Parser::parse(QStringLiteral(
            "<p><a href=\"https://a.example/?q=1&amp;x=%22&gt;\">one</a> &lt;a href=\"aloha:0\"&gt; "
            "<a href=\"https://b.example/\">two</a></p>"));
        const QString s = r.styledWithAddresses();
        QVERIFY2(s.contains(QLatin1String("<a href=\"https://a.example/?q=1&x=%22%3E\">one</a>")),
                 qPrintable(s));
        QVERIFY(s.contains(QLatin1String("<a href=\"https://b.example/\">two</a>")));
        QCOMPARE(s.count(QLatin1String("<a ")), 2);
    }

    void headingsStandOut()
    {
        const RichText r = Parser::parse(QStringLiteral("<h2>Rules</h2><p>Be kind.</p>"));
        QCOMPARE(r.plain, QStringLiteral("Rules\n\nBe kind."));
        QVERIFY(r.styled.startsWith(QLatin1String("<b>Rules</b>")));
    }

    void anEmojiOnlyLoadsFromTheWeb()
    {
        Parser::Context ctx;
        ctx.emojis = {emoji(QStringLiteral("x"), QStringLiteral("file://fileserver/share/x.png"), {})};
        const RichText r = Parser::parse(QStringLiteral("<p>:x:</p>"), ctx);
        QVERIFY(!r.styled.contains(QLatin1String("<img")));
        QCOMPARE(r.plain, QStringLiteral(":x:"));
    }

    void anchorWithoutHrefIsNotALinkButKeepsItsText()
    {
        const RichText r = Parser::parse(QStringLiteral("<p><a>just text</a></p>"));
        QVERIFY(r.links.isEmpty());
        QCOMPARE(r.plain, QStringLiteral("just text"));
    }

    void normaliseTagFollowsTheServersRule()
    {
        QCOMPARE(Parser::normaliseTag(u"#NextCloud"), QStringLiteral("nextcloud"));
        QCOMPARE(Parser::normaliseTag(u"nextcloud"), QStringLiteral("nextcloud"));
        QCOMPARE(Parser::normaliseTag(u"##double"), QStringLiteral("double"));
        QCOMPARE(Parser::normaliseTag(QString(200, u'a')).size(), 127);
    }

    // ---- Custom emoji ----------------------------------------------------

    void customEmojiBecomeImageRuns()
    {
        Parser::Context ctx;
        ctx.emojis = {emoji(QStringLiteral("blobcat"),
                            QStringLiteral("https://e.example/blobcat.png"), {})};
        const RichText r = Parser::parse(QStringLiteral("<p>hi :blobcat: there</p>"), ctx);
        QVERIFY(r.styled.contains(
            QLatin1String("<img src=\"https:/" "/e.example/blobcat.png\"")));
        QVERIFY(!r.styled.contains(QLatin1String(":blobcat:")));
        QCOMPARE(r.emojis.size(), 1);
        QCOMPARE(r.emojis.value(QStringLiteral("blobcat")).toString(),
                 QStringLiteral("https://e.example/blobcat.png"));
    }

    void unknownShortcodesAreLeftAlone()
    {
        const RichText r = Parser::parse(QStringLiteral("<p>a :nosuch: b</p>"));
        QVERIFY(r.styled.contains(QLatin1String(":nosuch:")));
        QVERIFY(r.emojis.isEmpty());
    }

    void reduceMotionPrefersTheStaticEmoji()
    {
        Parser::Context ctx;
        ctx.emojis = {emoji(QStringLiteral("spin"),
                            QStringLiteral("https://e.example/spin.gif"),
                            QStringLiteral("https://e.example/spin.png"))};
        ctx.animateEmoji = false;
        const RichText r = Parser::parse(QStringLiteral("<p>:spin:</p>"), ctx);
        QCOMPARE(r.emojis.value(QStringLiteral("spin")).toString(),
                 QStringLiteral("https://e.example/spin.png"));
    }

    void emojiInsideALinkStillResolves()
    {
        Parser::Context ctx;
        ctx.emojis = {emoji(QStringLiteral("x"), QStringLiteral("https://e.example/x.png"), {})};
        const RichText r = Parser::parse(QStringLiteral(
            "<p><a href=\"https://e.example\">:x:</a></p>"), ctx);
        QVERIFY(r.styled.contains(QLatin1String("e.example/x.png")));
        QVERIFY(r.styled.contains(QLatin1String(R"(<a href="aloha:0">)")));
    }

    // ---- Whole-status convenience ---------------------------------------

    void parseStatusUsesTheStatusOwnTables()
    {
        Status s;
        s.content  = QStringLiteral(
            "<p><a href=\"https://r.example/@bob\" class=\"mention\">@bob</a> :hi:</p>");
        s.mentions = {mention(QStringLiteral("7"), QStringLiteral("bob@r.example"),
                              QStringLiteral("https://r.example/@bob"))};
        s.emojis   = {emoji(QStringLiteral("hi"), QStringLiteral("https://r.example/hi.png"), {})};

        const RichText r = Parser::parseStatus(s);
        QCOMPARE(r.links.size(), 1);
        QCOMPARE(r.links[0].accountId, QStringLiteral("7"));
        QCOMPARE(r.emojis.size(), 1);
    }

    // ---- Performance: 12 §2 requires a bound on pathological input ------

    void pathologicalInputStaysWithinItsTimeBound()
    {
        // 50 KB of deeply nested formatting with entities and links.
        QString html;
        html.reserve(60000);
        while (html.size() < 50000) {
            html += QStringLiteral(
                "<p><b>a &amp; <i><a href=\"https://e.example/x\" class=\"mention\">"
                "@someone</a> &#128640; <s>text</s></i></b></p>");
        }
        QCOMPARE(html.size() >= 50000, true);

        QElapsedTimer timer;
        timer.start();
        const RichText r = Parser::parse(html);
        const qint64 elapsed = timer.elapsed();

        QVERIFY(!r.plain.isEmpty());
        // Generous, because CI machines are slow and this is a regression
        // guard against accidental quadratic behaviour, not a benchmark.
        QVERIFY2(elapsed < 250, qPrintable(QStringLiteral("took %1 ms").arg(elapsed)));
    }

    void deeplyNestedTagsDoNotRecurse()
    {
        // The parser is a flat loop; 10 000 levels must not blow a stack.
        QString html;
        for (int i = 0; i < 10000; ++i) { html += QStringLiteral("<b>"); }
        html += QStringLiteral("deep");
        for (int i = 0; i < 10000; ++i) { html += QStringLiteral("</b>"); }
        QCOMPARE(Parser::parse(html).plain, QStringLiteral("deep"));
    }
};

QTEST_GUILESS_MAIN(TestParser)
#include "tst_Parser.moc"
