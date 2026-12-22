// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/FilterEvaluator.h"

#include "aloha/html/Parser.h"

#include <QObject>

namespace aloha::ui {

namespace {

/// Folds one matching filter into the verdict so far.
void apply(const models::FilterV2& filter, FilterVerdict& verdict)
{
    if (filter.action == models::FilterAction::Hide) {
        verdict = {QStringLiteral("hide"), filter.title};
    } else if (verdict.action.isEmpty()) {
        verdict = {QStringLiteral("warn"), filter.title};
    }
}

}  // namespace

FilterVerdict filterVerdict(const QList<models::FilterV2>& filters, models::FilterContext context,
                            const models::Status& status)
{
    FilterVerdict verdict;
    if (filters.isEmpty() || status.id.isEmpty()) {
        return verdict;
    }
    const models::Status& s = status.displayed();
    const QString text = html::Parser::plainText(s.content) + u' ' + s.spoilerText;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    for (const models::FilterV2& f : filters) {
        if (verdict.hides()) {
            break;
        }
        if (!f.isExpired(now) && f.appliesIn(context)
            && (f.statusIds.contains(s.id) || f.statusIds.contains(status.id) || f.matches(text))) {
            apply(f, verdict);
        }
    }
    return verdict;
}

FilterVerdict serverFilterVerdict(models::FilterContext context, const models::Status& status)
{
    FilterVerdict verdict;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const auto judge = [&](const QList<models::FilterV2>& matched) {
        for (const models::FilterV2& f : matched) {
            if (!verdict.hides() && !f.isExpired(now)
                && (f.contexts.isEmpty() || f.appliesIn(context))) {
                apply(f, verdict);
            }
        }
    };
    judge(status.filtered);
    if (status.reblog) {
        judge(status.reblog->filtered);
    }
    return verdict;
}

FilterVerdict notificationVerdict(const QList<models::FilterV2>& filters, const models::Status& status)
{
    const FilterVerdict server = serverFilterVerdict(models::FilterContext::Notifications, status);
    if (server.hides()) {
        return server;
    }
    const FilterVerdict own = filterVerdict(filters, models::FilterContext::Notifications, status);
    return own.action.isEmpty() ? server : own;
}

QString previewText(const models::Status& status, const FilterVerdict& verdict)
{
    if (verdict.hides()) {
        return {};
    }
    if (verdict.warns()) {
        return QObject::tr("Filtered: %1").arg(verdict.title);
    }
    const models::Status& s = status.displayed();
    // A content warning stands in for the words it covers.
    return s.hasContentWarning() ? s.spoilerText.trimmed()
                                 : html::Parser::parseStatus(s).plain.simplified();
}

}  // namespace aloha::ui
