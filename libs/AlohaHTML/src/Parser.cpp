// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/html/Parser.h"

#include "aloha/html/LinkSafety.h"
#include "aloha/models/SafeText.h"

#include <QCryptographicHash>
#include <QRegularExpression>

namespace aloha::html {
namespace {

struct Attribute {
    QStringView name;
    QString     value;
};

struct TagToken {
    QStringView      name;
    bool             closing = false;
    bool             selfClosing = false;
    QList<Attribute> attributes;

    [[nodiscard]] QString attribute(QLatin1StringView key) const
    {
        for (const Attribute& a : attributes) {
            if (a.name.compare(key, Qt::CaseInsensitive) == 0) {
                return a.value;
            }
        }
        return {};
    }
};

enum class TagResult {
    Ok,
    /// Not a tag at all: a bare '<' in prose, as in "a < b". The caller emits
    /// it as text, because malformed markup must not lose content.
    NotATag,
    /// A tag that started well and ran off the end of the input. This is a
    /// truncated document rather than prose, so the caller drops the
    /// remainder — rendering "</p" as literal text in a timeline row is
    /// worse than dropping a fragment the server already cut short.
    Truncated,
};

TagResult readTag(QStringView html, qsizetype& pos, TagToken& out)
{
    const qsizetype start = pos;
    qsizetype i = pos + 1;
    if (i >= html.size()) {
        return TagResult::NotATag;
    }
    out = TagToken{};
    if (html[i] == u'/') {
        out.closing = true;
        ++i;
    }
    const qsizetype nameStart = i;
    while (i < html.size() && (html[i].isLetterOrNumber() || html[i] == u'-')) {
        ++i;
    }
    if (i == nameStart) {
        pos = start;
        return TagResult::NotATag;
    }
    out.name = html.sliced(nameStart, i - nameStart);

    while (i < html.size() && html[i] != u'>') {
        while (i < html.size() && html[i].isSpace()) {
            ++i;
        }
        if (i < html.size() && html[i] == u'/') {
            out.selfClosing = true;
            ++i;
            continue;
        }
        if (i >= html.size() || html[i] == u'>') {
            break;
        }
        const qsizetype attrStart = i;
        while (i < html.size() && html[i] != u'=' && html[i] != u'>'
               && !html[i].isSpace()) {
            ++i;
        }
        if (i == attrStart) {
            ++i;   // an unexpected character; skip it rather than looping
            continue;
        }
        Attribute attr;
        attr.name = html.sliced(attrStart, i - attrStart);
        while (i < html.size() && html[i].isSpace()) {
            ++i;
        }
        if (i < html.size() && html[i] == u'=') {
            ++i;
            while (i < html.size() && html[i].isSpace()) {
                ++i;
            }
            if (i < html.size() && (html[i] == u'"' || html[i] == u'\'')) {
                const QChar quote = html[i];
                ++i;
                const qsizetype valueStart = i;
                while (i < html.size() && html[i] != quote) {
                    ++i;
                }
                attr.value = Parser::decodeEntities(
                    html.sliced(valueStart, i - valueStart));
                if (i < html.size()) {
                    ++i;
                }
            } else {
                const qsizetype valueStart = i;
                while (i < html.size() && !html[i].isSpace() && html[i] != u'>') {
                    ++i;
                }
                attr.value = Parser::decodeEntities(
                    html.sliced(valueStart, i - valueStart));
            }
        }
        out.attributes.push_back(std::move(attr));
    }
    if (i >= html.size()) {
        pos = start;
        return TagResult::Truncated;
    }
    pos = i + 1;
    return TagResult::Ok;
}

bool isOneOf(QStringView name, std::initializer_list<QLatin1StringView> set)
{
    for (const QLatin1StringView candidate : set) {
        if (name.compare(candidate, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

/// Mastodon marks mentions and hashtags with classes rather than with
/// distinct elements, so classification reads the class attribute.
LinkKind classifyAnchor(const TagToken& tag, const QString& href)
{
    const QString cls = tag.attribute(QLatin1StringView("class"));
    // Before mentions: Mastodon marks a hashtag class="mention hashtag".
    if (cls.contains(QLatin1String("hashtag"), Qt::CaseInsensitive)) {
        return LinkKind::Hashtag;
    }
    if (cls.contains(QLatin1String("mention"), Qt::CaseInsensitive)) {
        // "u-url mention" is the microformats pairing Mastodon emits.
        return LinkKind::Mention;
    }
    // Some servers omit the class. Fall back to the URL shape.
    if (href.contains(QLatin1String("/tags/"))) {
        return LinkKind::Hashtag;
    }
    return LinkKind::Url;
}

void appendEscaped(QString& out, QStringView text)
{
    for (const QChar c : text) {
        switch (c.unicode()) {
        case u'&': out += QLatin1String("&amp;");  break;
        case u'<': out += QLatin1String("&lt;");   break;
        case u'>': out += QLatin1String("&gt;");   break;
        default:   out += c;                       break;
        }
    }
}

/// Builder holding the two parallel outputs plus the block-level bookkeeping.
class Builder {
public:
    QString styled;
    QString plain;
    QList<LinkTarget> links;
    QHash<QString, QUrl> emojis;

    void text(QStringView decoded)
    {
        if (decoded.isEmpty()) {
            return;
        }
        flushPendingBreaks();
        appendEscaped(styled, decoded);
        plain += decoded;
    }

    void rawStyled(QLatin1StringView markup)
    {
        flushPendingBreaks();
        styled += markup;
    }

    void rawStyled(const QString& markup)
    {
        flushPendingBreaks();
        styled += markup;
    }

    /// Both outputs get a line break, but leading and consecutive breaks are
    /// swallowed so a <p></p> pair or a trailing <br> does not leave a hole.
    void lineBreak(int count = 1)
    {
        if (plain.isEmpty() && styled.isEmpty()) {
            return;
        }
        pendingBreaks_ = std::max(pendingBreaks_, count);
    }

    void image(const QString& source, const QString& alt)
    {
        flushPendingBreaks();
        styled += QStringLiteral(R"(<img src="%1" height="16" width="16">)")
                      .arg(source.toHtmlEscaped());
        plain += alt;
    }

    int addLink(LinkTarget target)
    {
        links.push_back(std::move(target));
        return static_cast<int>(links.size()) - 1;
    }

    [[nodiscard]] QString finishStyled()
    {
        return styled;
    }

private:
    void flushPendingBreaks()
    {
        if (pendingBreaks_ <= 0) {
            return;
        }
        for (int i = 0; i < pendingBreaks_; ++i) {
            styled += QLatin1String("<br>");
            plain  += u'\n';
        }
        pendingBreaks_ = 0;
    }

    int pendingBreaks_ = 0;
};

/// List nesting state: ordered lists need a running counter each.
struct ListState {
    bool ordered = false;
    int  index   = 0;
};

}  // namespace

RichText Parser::parse(const QString& html, const Context& context)
{
    Builder b;

    // Resolve tables once, so a status with forty mentions is still linear.
    QHash<QString, const models::Mention*> mentionsByAcct;
    QHash<QString, const models::Mention*> mentionsByUrl;
    for (const models::Mention& m : context.mentions) {
        mentionsByAcct.insert(m.acct.toLower(), &m);
        if (!m.url.isEmpty()) {
            mentionsByUrl.insert(m.url.toString(), &m);
        }
    }
    QHash<QString, const models::Tag*> tagsByName;
    for (const models::Tag& t : context.tags) {
        tagsByName.insert(normaliseTag(t.name), &t);
    }
    QHash<QString, const models::CustomEmoji*> emojiByShortcode;
    for (const models::CustomEmoji& e : context.emojis) {
        emojiByShortcode.insert(e.shortcode, &e);
    }

    QList<ListState> lists;
    int blockquoteDepth = 0;
    int anchorDepth     = 0;
    // The depth at which the current link opened. An <a> inside it is read as
    // part of its text, so what a link shows is all checked against one href.
    int linkDepth       = 0;
    // The text inside the current anchor, needed because a hashtag's name
    // lives in the link text rather than in an attribute.
    QString  anchorText;
    qsizetype anchorLinkIndex = -1;

    qsizetype pos = 0;
    const QStringView view{html};

    auto emitText = [&](QStringView decoded) {
        // A link's text loses every character that reorders text, the rest of
        // the post the overrides, since one left open runs on into a link.
        const QString text = models::withoutBidiControls(
            decoded.toString(), anchorLinkIndex >= 0 ? models::BidiScope::All
                                                     : models::BidiScope::Overrides);
        if (anchorLinkIndex >= 0) {
            anchorText += text;
        }
        b.text(text);
    };

    // Checks a link against the text it showed, then closes it.
    auto closeLink = [&] {
        LinkTarget& target = b.links[anchorLinkIndex];
        if (target.kind == LinkKind::Hashtag) {
            // A hashtag's name is its link text, which is only known now.
            target.tag = normaliseTag(anchorText);
            if (const auto it = tagsByName.constFind(target.tag);
                it != tagsByName.constEnd() && !(*it)->url.isEmpty()) {
                target.url = (*it)->url;
            }
        } else {
            // The class attribute is the sender's to write: a mention whose
            // text names somebody other than its href is only a web link.
            if (target.kind == LinkKind::Mention
                && !textNamesAccount(anchorText, target.acct, target.url)) {
                target.kind = LinkKind::Url;
                target.accountId.clear();
                target.acct.clear();
            }
            // A web link whose text reads as an address on another host shows
            // the real one after it, in its ASCII form where letters could
            // be look-alikes.
            const QString actual = target.url.host(QUrl::FullyEncoded);
            if (target.kind == LinkKind::Url && !actual.isEmpty()) {
                const std::optional<QString> claimed = claimedHost(anchorText);
                if (claimed && !hostMatches(actual, *claimed)) {
                    b.text(QStringLiteral(" (%1)").arg(actual));
                }
            }
        }
        b.rawStyled(QLatin1String("</a>"));
        anchorText.clear();
        anchorLinkIndex = -1;
    };

    while (pos < view.size()) {
        const qsizetype next = view.indexOf(u'<', pos);
        if (next < 0) {
            emitText(decodeEntities(view.sliced(pos)));
            break;
        }
        if (next > pos) {
            emitText(decodeEntities(view.sliced(pos, next - pos)));
        }

        // Comments and doctypes are skipped wholesale.
        if (view.sliced(next).startsWith(QLatin1String("<!--"))) {
            const qsizetype end = view.indexOf(QLatin1String("-->"), next);
            pos = (end < 0) ? view.size() : end + 3;
            continue;
        }

        qsizetype cursor = next;
        TagToken tag;
        switch (readTag(view, cursor, tag)) {
        case TagResult::NotATag:
            emitText(QStringLiteral("<"));
            pos = next + 1;
            continue;
        case TagResult::Truncated:
            pos = view.size();
            continue;
        case TagResult::Ok:
            break;
        }
        pos = cursor;

        const QStringView name = tag.name;

        if (isOneOf(name, {QLatin1StringView("br")})) {
            b.lineBreak(1);
        } else if (isOneOf(name, {QLatin1StringView("p")})) {
            b.lineBreak(tag.closing ? 2 : 1);
        } else if (isOneOf(name, {QLatin1StringView("strong"), QLatin1StringView("b")})) {
            b.rawStyled(tag.closing ? QLatin1String("</b>") : QLatin1String("<b>"));
        } else if (isOneOf(name, {QLatin1StringView("em"), QLatin1StringView("i")})) {
            b.rawStyled(tag.closing ? QLatin1String("</i>") : QLatin1String("<i>"));
        } else if (isOneOf(name, {QLatin1StringView("del"), QLatin1StringView("s"),
                                  QLatin1StringView("strike")})) {
            b.rawStyled(tag.closing ? QLatin1String("</s>") : QLatin1String("<s>"));
        } else if (isOneOf(name, {QLatin1StringView("u"), QLatin1StringView("ins")})) {
            b.rawStyled(tag.closing ? QLatin1String("</u>") : QLatin1String("<u>"));
        } else if (isOneOf(name, {QLatin1StringView("code"), QLatin1StringView("pre"),
                                  QLatin1StringView("kbd"), QLatin1StringView("samp")})) {
            // StyledText has no <code>; a monospace font run is the closest
            // thing its parser understands.
            const bool block = name.compare(QLatin1StringView("pre"),
                                            Qt::CaseInsensitive) == 0;
            if (block) {
                b.lineBreak(1);
            }
            b.rawStyled(tag.closing
                            ? QLatin1String("</font>")
                            : QLatin1String(R"(<font face="monospace">)"));
        } else if (isOneOf(name, {QLatin1StringView("blockquote")})) {
            if (tag.closing) {
                blockquoteDepth = std::max(0, blockquoteDepth - 1);
                b.lineBreak(2);
            } else {
                ++blockquoteDepth;
                b.lineBreak(2);
            }
        } else if (isOneOf(name, {QLatin1StringView("ul"), QLatin1StringView("ol")})) {
            if (tag.closing) {
                if (!lists.isEmpty()) {
                    lists.removeLast();
                }
                b.lineBreak(lists.isEmpty() ? 2 : 1);
            } else {
                lists.push_back(ListState{
                    name.compare(QLatin1StringView("ol"), Qt::CaseInsensitive) == 0, 0});
                b.lineBreak(1);
            }
        } else if (isOneOf(name, {QLatin1StringView("li")})) {
            if (!tag.closing) {
                b.lineBreak(1);
                // Bullets are drawn by hand rather than relying on
                // QQuickStyledText's list handling, which differs from
                // QTextDocument's and is not worth depending on.
                QString indent;
                for (qsizetype i = 1; i < lists.size(); ++i) {
                    indent += QStringLiteral("    ");
                }
                QString marker = QStringLiteral("• ");
                if (!lists.isEmpty() && lists.last().ordered) {
                    marker = QStringLiteral("%1. ").arg(++lists.last().index);
                }
                b.text(indent + marker);
            }
        } else if (isOneOf(name, {QLatin1StringView("a")})) {
            if (tag.closing) {
                if (anchorDepth > 0) {
                    if (anchorLinkIndex >= 0 && anchorDepth == linkDepth) {
                        closeLink();
                    }
                    --anchorDepth;
                }
            } else {
                ++anchorDepth;
                const QString href = tag.attribute(QLatin1StringView("href"));
                // An anchor with no href is not a link; its text still
                // belongs in the output.
                if (!href.isEmpty() && anchorLinkIndex < 0) {
                    LinkTarget target;
                    target.kind = classifyAnchor(tag, href);
                    target.url  = QUrl(href);
                    if (target.kind == LinkKind::Mention) {
                        // Resolve against the status's own mentions array so
                        // the click routes in-app rather than to a browser;
                        // then by the handle the address spells.
                        const models::Mention* known = mentionsByUrl.value(href);
                        const QString handle = handleFromProfileUrl(target.url);
                        if (known == nullptr) {
                            known = mentionsByAcct.value(handle.toLower());
                        }
                        target.accountId = known != nullptr ? known->id : QString();
                        target.acct      = known != nullptr ? known->acct : handle;
                    }
                    linkDepth       = anchorDepth;
                    anchorLinkIndex = b.addLink(std::move(target));
                    b.rawStyled(QStringLiteral(R"(<a href="%1">)")
                                    .arg(RichText::hrefForIndex(
                                        static_cast<int>(anchorLinkIndex))));
                }
            }
        } else if (isOneOf(name, {QLatin1StringView("span"), QLatin1StringView("div"),
                                  QLatin1StringView("small"), QLatin1StringView("big"),
                                  QLatin1StringView("sub"), QLatin1StringView("sup"),
                                  QLatin1StringView("h1"), QLatin1StringView("h2"),
                                  QLatin1StringView("h3"), QLatin1StringView("h4"),
                                  QLatin1StringView("h5"), QLatin1StringView("h6")})) {
            // Stripped to their text content, per 01 §3. Headings and divs
            // still break the line.
            if (name.startsWith(u'h') && name.size() == 2) {
                b.lineBreak(tag.closing ? 0 : 2);
                b.rawStyled(tag.closing ? QLatin1String("</b>") : QLatin1String("<b>"));
                b.lineBreak(tag.closing ? 2 : 0);
            } else if (name.compare(QLatin1StringView("div"), Qt::CaseInsensitive) == 0) {
                b.lineBreak(1);
            }
        }
        // Everything else is dropped, keeping its text content — which the
        // loop already emits, since only the tags are consumed here.
    }
    // A link left open still owes its check.
    if (anchorLinkIndex >= 0) {
        closeLink();
    }

    // A mention whose anchor the server did not mark can still be matched
    // from the plain text, which is what a server sending bare @handles does.
    // Custom emoji are resolved last, over the finished styled output, so a
    // shortcode inside a link or bold run is still replaced.
    if (!emojiByShortcode.isEmpty()) {
        static const QRegularExpression shortcodeRe(
            QStringLiteral(":([A-Za-z0-9_+-]+):"));
        QString replacedStyled;
        replacedStyled.reserve(b.styled.size());
        qsizetype last = 0;
        auto it = shortcodeRe.globalMatch(b.styled);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            const QString shortcode = m.captured(1);
            const auto found = emojiByShortcode.constFind(shortcode);
            if (found == emojiByShortcode.constEnd()) {
                continue;
            }
            const QUrl url = context.animateEmoji ? (*found)->url : (*found)->staticUrl;
            b.emojis.insert(shortcode, url);

            replacedStyled += QStringView{b.styled}.sliced(last, m.capturedStart() - last);
            // The emoji's own address: Text fetches StyledText images through
            // the engine's network access manager and caches them. A
            // shortcode alone would not do as a key — :blobcat: on one server
            // is not :blobcat: on another. An emoji without a usable address
            // stays as its shortcode.
            // Only a web address: a file: one would make Windows sign in to
            // whatever server it names.
            if (!models::isWebUrl(url)) {
                replacedStyled += m.captured(0);
            } else {
                replacedStyled += QStringLiteral(
                                      R"(<img src="%1" height="18" width="18">)")
                                      .arg(url.toString(QUrl::FullyEncoded).toHtmlEscaped());
            }
            last = m.capturedEnd();
        }
        if (last > 0) {
            replacedStyled += QStringView{b.styled}.sliced(last);
            b.styled = replacedStyled;
        }
    }

    RichText out;
    out.styled = b.finishStyled();
    out.plain  = b.plain.trimmed();
    out.links  = std::move(b.links);
    out.emojis = std::move(b.emojis);
    return out;
}

RichText Parser::parseStatus(const models::Status& status, bool animateEmoji)
{
    Context context;
    context.mentions     = status.mentions;
    context.tags         = status.tags;
    context.emojis       = status.emojis;
    context.animateEmoji = animateEmoji;
    return parse(status.content, context);
}

QString Parser::plainText(const QString& html)
{
    // The same walk, without building styled output. Kept as a separate
    // entry point because the store derives plain_text at write time for
    // every status, and most of them are never rendered.
    return parse(html, {}).plain;
}

}  // namespace aloha::html
