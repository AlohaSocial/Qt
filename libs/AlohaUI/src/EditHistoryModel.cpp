// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/EditHistoryModel.h"

#include "aloha/html/Parser.h"
#include "aloha/ui/TimelineModel.h"

#include <QJsonArray>
#include <QRegularExpression>

#include <algorithm>

namespace aloha::ui {
namespace {

/// A word and the whitespace in front of it, so the diff can be written
/// back with the newer version's spacing and line breaks.
struct Word {
    QString text;
    QString before;
};

QList<Word> words(const QString& text)
{
    static const QRegularExpression re(QStringLiteral("(\\s*)([^\\s]+)"));
    QList<Word> out;
    auto it = re.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out.append({m.captured(2), m.captured(1)});
    }
    return out;
}

/// What goes between two words: a line break stays one (at most a blank
/// line), anything else is one space.
QString separator(const QString& whitespace)
{
    const auto breaks = whitespace.count(u'\n');
    return breaks > 0 ? QStringLiteral("<br>").repeated(std::min<qsizetype>(breaks, 2))
                      : QStringLiteral(" ");
}

}  // namespace

EditHistoryModel::EditHistoryModel(QObject* parent) : QAbstractListModel(parent) {}

int EditHistoryModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(versions_.size());
}

QHash<int, QByteArray> EditHistoryModel::roleNames() const
{
    return {
        {LabelRole, "label"},
        {TimeTextRole, "timeText"},
        {ContentStyledRole, "contentStyled"},
        {ContentPlainRole, "contentPlain"},
        {SpoilerTextRole, "spoilerText"},
        {MediaRole, "media"},
        {PollOptionsRole, "pollOptions"},
    };
}

QVariant EditHistoryModel::data(const QModelIndex& index, int role) const
{
    if (index.row() < 0 || index.row() >= versions_.size()) {
        return {};
    }
    const Version& v = versions_.at(index.row());
    switch (role) {
    case LabelRole:
        // The web app's words.
        return index.row() == 0 ? tr("As first posted") : tr("Edited");
    case TimeTextRole:      return absoluteTime(v.edit.createdAt.value_or(QDateTime()));
    case ContentStyledRole: return v.styled;
    case ContentPlainRole:  return v.plain;
    case SpoilerTextRole:   return v.edit.spoilerText;
    case MediaRole: {
        QStringList lines;
        for (const models::MediaAttachment& a : v.edit.attachments) {
            lines.append(a.hasDescription() ? a.description.trimmed()
                                            : tr("A photo with no description"));
        }
        return lines;
    }
    case PollOptionsRole:   return v.edit.pollOptions;
    default:                return {};
    }
}

void EditHistoryModel::setClient(network::ApiClient* client)
{
    client_ = client;
}

QString EditHistoryModel::emptyText() const
{
    if (loading_ || !error_.isEmpty() || !versions_.isEmpty() || statusId_.isEmpty()) {
        return {};
    }
    return markedEdited_
               ? tr("This post is marked as edited, but its revision history is unavailable.")
               : tr("This post has not been edited.");
}

void EditHistoryModel::setState(bool loading, const QString& error)
{
    loading_ = loading;
    error_ = error;
    Q_EMIT stateChanged();
}

void EditHistoryModel::clear()
{
    ++generation_;
    beginResetModel();
    versions_.clear();
    endResetModel();
    statusId_.clear();
    Q_EMIT countChanged();
    setState(false, {});
}

void EditHistoryModel::load(const QString& statusId, bool markedEdited)
{
    clear();
    statusId_ = statusId;
    markedEdited_ = markedEdited;
    reload();
}

void EditHistoryModel::reload()
{
    if (client_ == nullptr || statusId_.isEmpty()) {
        return;
    }
    const int generation = ++generation_;
    setState(true, {});
    client_->send(network::Endpoint::statuses::history(statusId_))
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != generation_) {
                return;   // closed, or another post's history asked for since
            }
            if (!r) {
                setState(false, tr("Could not load this post's edit history."));
                return;
            }
            setVersions(models::lossyArray<models::StatusEdit>(r->json().array()));
            setState(false, {});
        });
}

void EditHistoryModel::setVersions(QList<models::StatusEdit> edits)
{
    // Oldest first, as the server lists them and as the web app shows them.
    std::stable_sort(edits.begin(), edits.end(),
                     [](const models::StatusEdit& a, const models::StatusEdit& b) {
                         return a.createdAt.value_or(QDateTime())
                              < b.createdAt.value_or(QDateTime());
                     });
    beginResetModel();
    versions_.clear();
    QString previous;
    for (qsizetype i = 0; i < edits.size(); ++i) {
        Version v;
        v.edit = std::move(edits[i]);
        html::Parser::Context context;
        context.emojis = v.edit.emojis;
        const html::RichText rich = html::Parser::parse(v.edit.content, context);
        v.plain = rich.plain;
        // The first version is as it was; each later one shows what changed.
        v.styled = i == 0 ? rich.styled : diffStyled(previous, rich.plain);
        previous = rich.plain;
        versions_.append(std::move(v));
    }
    endResetModel();
    Q_EMIT countChanged();
}

QString EditHistoryModel::diffStyled(const QString& before, const QString& after)
{
    const QList<Word> a = words(before);
    const QList<Word> b = words(after);
    const qsizetype n = a.size();
    const qsizetype m = b.size();

    QString out;
    const auto append = [&out](const QString& whitespace, const QString& text) {
        if (!out.isEmpty()) {
            out += separator(whitespace);
        }
        out += text;
    };
    // A table this large is a post rewritten wholesale; show it as it is.
    if (n * m > 2'000'000) {
        for (const Word& w : b) {
            append(w.before, w.text.toHtmlEscaped());
        }
        return out;
    }
    // Longest common subsequence over words, filled from the end so the
    // walk below goes forwards.
    QList<quint16> table((n + 1) * (m + 1), 0);
    const auto at = [m](qsizetype i, qsizetype j) { return i * (m + 1) + j; };
    for (qsizetype i = n - 1; i >= 0; --i) {
        for (qsizetype j = m - 1; j >= 0; --j) {
            table[at(i, j)] = a.at(i).text == b.at(j).text
                                  ? static_cast<quint16>(table.at(at(i + 1, j + 1)) + 1)
                                  : std::max(table.at(at(i + 1, j)), table.at(at(i, j + 1)));
        }
    }

    // A run of changes is written as what went, struck through, then what
    // came, in bold.
    QStringList removed;
    QString added;
    QString addedBefore;
    const auto flush = [&] {
        if (!removed.isEmpty()) {
            append(QStringLiteral(" "),
                   QStringLiteral("<s>") + removed.join(u' ') + QStringLiteral("</s>"));
            removed.clear();
        }
        if (!added.isEmpty()) {
            append(addedBefore, QStringLiteral("<b>") + added + QStringLiteral("</b>"));
            added.clear();
        }
    };
    qsizetype i = 0;
    qsizetype j = 0;
    while (i < n || j < m) {
        if (i < n && j < m && a.at(i).text == b.at(j).text) {
            flush();
            append(b.at(j).before, b.at(j).text.toHtmlEscaped());
            ++i;
            ++j;
        } else if (j < m && (i == n || table.at(at(i, j + 1)) >= table.at(at(i + 1, j)))) {
            if (added.isEmpty()) {
                addedBefore = b.at(j).before;
            } else {
                added += separator(b.at(j).before);
            }
            added += b.at(j).text.toHtmlEscaped();
            ++j;
        } else {
            removed.append(a.at(i).text.toHtmlEscaped());
            ++i;
        }
    }
    flush();
    return out;
}

}  // namespace aloha::ui
