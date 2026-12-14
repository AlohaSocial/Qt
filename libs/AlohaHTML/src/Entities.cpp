// SPDX-License-Identifier: GPL-3.0-or-later
// Entity decoding, split out because it is the one piece with a large table
// and it is tested on its own.

#include "aloha/html/Parser.h"

#include <QHash>

namespace aloha::html {
namespace {

const QHash<QStringView, char16_t>& namedEntities()
{
    static const QHash<QStringView, char16_t> table{
        {u"amp", u'&'},     {u"lt", u'<'},      {u"gt", u'>'},
        {u"quot", u'"'},    {u"apos", u'\''},   {u"nbsp", u' '},
        {u"copy", u'©'}, {u"reg", u'®'}, {u"trade", u'™'},
        {u"hellip", u'…'}, {u"mdash", u'—'}, {u"ndash", u'–'},
        {u"lsquo", u'‘'},  {u"rsquo", u'’'},
        {u"ldquo", u'“'},  {u"rdquo", u'”'},
        {u"laquo", u'«'},  {u"raquo", u'»'},
        {u"deg", u'°'},    {u"middot", u'·'},
        {u"bull", u'•'},   {u"dagger", u'†'},
        {u"euro", u'€'},   {u"pound", u'£'}, {u"yen", u'¥'},
        {u"cent", u'¢'},   {u"sect", u'§'},  {u"para", u'¶'},
        {u"times", u'×'},  {u"divide", u'÷'},
        {u"frac12", u'½'}, {u"frac14", u'¼'},
        {u"sup2", u'²'},   {u"sup3", u'³'},
        {u"larr", u'←'},   {u"rarr", u'→'},
        {u"uarr", u'↑'},   {u"darr", u'↓'},
        {u"harr", u'↔'},   {u"ne", u'≠'},
        {u"le", u'≤'},     {u"ge", u'≥'},
        {u"shy", u'­'},    {u"ensp", u' '},       {u"emsp", u' '},
        {u"thinsp", u' '}, {u"zwnj", u'‌'},  {u"zwj", u'‍'},
    };
    return table;
}

}  // namespace

QString Parser::decodeEntities(QStringView in)
{
    if (!in.contains(u'&')) {
        return in.toString();   // the common case allocates nothing extra
    }
    QString out;
    out.reserve(in.size());

    qsizetype i = 0;
    while (i < in.size()) {
        const QChar c = in[i];
        if (c != u'&') {
            out.append(c);
            ++i;
            continue;
        }
        // Find the terminating ';' within a sane window. An unterminated '&'
        // is a literal ampersand, which real status content does contain.
        const qsizetype limit = std::min(in.size(), i + 12);
        qsizetype semi = -1;
        for (qsizetype j = i + 1; j < limit; ++j) {
            if (in[j] == u';') { semi = j; break; }
            if (in[j].isSpace() || in[j] == u'&') { break; }
        }
        if (semi < 0) {
            out.append(c);
            ++i;
            continue;
        }
        const QStringView body = in.sliced(i + 1, semi - i - 1);
        bool handled = false;

        if (!body.isEmpty() && body.front() == u'#') {
            const bool hex = body.size() > 1
                          && (body[1] == u'x' || body[1] == u'X');
            const QStringView digits = body.sliced(hex ? 2 : 1);
            bool ok = false;
            const uint code = digits.toUInt(&ok, hex ? 16 : 10);
            // Reject surrogates and out-of-range values rather than emitting
            // an invalid QChar.
            if (ok && code != 0 && code <= 0x10FFFF
                && !(code >= 0xD800 && code <= 0xDFFF)) {
                if (QChar::requiresSurrogates(code)) {
                    out.append(QChar(QChar::highSurrogate(code)));
                    out.append(QChar(QChar::lowSurrogate(code)));
                } else {
                    out.append(QChar(static_cast<char16_t>(code)));
                }
                handled = true;
            }
        } else if (const auto it = namedEntities().constFind(body);
                   it != namedEntities().constEnd()) {
            out.append(QChar(*it));
            handled = true;
        }

        if (handled) {
            i = semi + 1;
        } else {
            out.append(c);
            ++i;
        }
    }
    return out;
}

QString Parser::normaliseTag(QStringView in)
{
    QStringView v = in;
    while (!v.isEmpty() && v.front() == u'#') {
        v = v.sliced(1);
    }
    QString out = v.toString().toLower();
    if (out.size() > 127) {
        out.truncate(127);
    }
    return out;
}

}  // namespace aloha::html
