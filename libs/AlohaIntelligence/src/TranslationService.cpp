// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/intelligence/TranslationService.h"

#include <QLocale>
#include <QRegularExpression>

namespace aloha::intelligence {
namespace {

/// Language tags arrive in every shape a server or a locale can produce:
/// "en", "en-GB", "en_GB", "EN". The translation table is keyed on the bare
/// subtag, so everything is narrowed to that before comparison.
QString baseTag(const QString& tag)
{
    const QString trimmed = tag.trimmed().toLower();
    const qsizetype cut = trimmed.indexOf(QRegularExpression(QStringLiteral("[-_]")));
    return cut < 0 ? trimmed : trimmed.left(cut);
}

}  // namespace

QStringList TranslationService::systemPreferredLanguages()
{
    QStringList out;
    // QLocale::uiLanguages is ordered by the person's own preference, which
    // is the ordering 10 §4 wants — not the single system locale.
    const QStringList uiLanguages = QLocale::system().uiLanguages();
    for (const QString& tag : uiLanguages) {
        const QString base = baseTag(tag);
        if (!base.isEmpty() && !out.contains(base)) {
            out.append(base);
        }
    }
    if (out.isEmpty()) {
        out.append(QStringLiteral("en"));
    }
    return out;
}

QString TranslationService::targetLanguageFor(
    const QString& sourceLanguage, const QStringList& preferredLanguages,
    const models::ServerCapabilities& caps)
{
    if (!isAvailable(caps)) {
        return {};
    }
    const QString source = baseTag(sourceLanguage);
    if (source.isEmpty()) {
        // 04 §2 — a status with no language is not assumed to be foreign.
        // Offering Translate on every untagged post is how a client ends up
        // translating text that was already readable.
        return {};
    }

    // The capability table maps a source language to the targets the server
    // will translate it into. A pair it does not offer means the action is
    // absent for that status, not present and failing — 10 §4.
    const QStringList offered = caps.translationLanguages.value(source);
    if (offered.isEmpty()) {
        return {};
    }
    for (const QString& preferred : preferredLanguages) {
        const QString target = baseTag(preferred);
        if (target == source) {
            // The reader already reads this. Nothing to translate into.
            return {};
        }
        for (const QString& candidate : offered) {
            if (baseTag(candidate) == target) {
                return target;
            }
        }
    }
    return {};
}

bool TranslationService::shouldOffer(const QString& sourceLanguage,
                                     const QStringList& preferredLanguages,
                                     const models::ServerCapabilities& caps)
{
    return !targetLanguageFor(sourceLanguage, preferredLanguages, caps).isEmpty();
}

}  // namespace aloha::intelligence
