// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 10 §3 — a pure-virtual interface, so AlohaUI compiles and tests without a
// server. The library is one fifth its Apple counterpart's size for exactly
// the reason 10 §1 gives: four of the five Apple features have no provider
// here, and a stub is worse than an absence.
//
// 10 §5 is load-bearing: the only text that leaves this machine because of
// anything in this library is a status the person pressed Translate on, and
// it goes to their own server. Any change that makes that false rewrites
// docs/10 §5 in the same commit.

#include "aloha/models/ServerCapabilities.h"

#include <QObject>
#include <QString>

namespace aloha::intelligence {

struct Translation {
    QString content;          // HTML, as the status body is
    QString detectedSourceLanguage;
    /// 10 §4 — "Translated by your server". Shown verbatim; a person should
    /// know where their words went even when there is only one possible answer.
    QString providerName;
};

class TranslationService : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;
    ~TranslationService() override = default;

    /// 10 §3 — both halves. A server advertising translation but no language
    /// pairs cannot translate anything, and the Settings section is hidden
    /// entirely rather than shown disabled: this is the administrator's
    /// decision and the reader can do nothing about it.
    [[nodiscard]] static bool isAvailable(const models::ServerCapabilities& caps)
    {
        return caps.translation && !caps.translationLanguages.isEmpty();
    }

    /// 10 §4 — the target language, narrowed to a pair the server advertises.
    /// Empty means this status cannot be translated on this server, in which
    /// case the action is absent rather than present and failing.
    [[nodiscard]] static QString targetLanguageFor(
        const QString& sourceLanguage, const QStringList& preferredLanguages,
        const models::ServerCapabilities& caps);

    /// 10 §4 — the action appears only where the status's language differs
    /// from every language the reader reads.
    [[nodiscard]] static bool shouldOffer(const QString& sourceLanguage,
                                          const QStringList& preferredLanguages,
                                          const models::ServerCapabilities& caps);

    /// The reader's languages, most preferred first, as two-letter codes.
    [[nodiscard]] static QStringList systemPreferredLanguages();

    virtual void translate(const QString& statusId, const QString& sourceLanguage,
                           const QString& targetLanguage) = 0;
    /// 10 §4 — the undo affordance. Drops the cached result so a second
    /// Translate re-asks rather than replaying a stale answer.
    virtual void forget(const QString& statusId) = 0;

Q_SIGNALS:
    void translated(const QString& statusId, const Translation&);
    /// 10 §3 — a 503 is presented as "Your server can't translate that right
    /// now" and stops there: there is no on-device path to fall through to.
    void failed(const QString& statusId, const QString& reason);
};

}  // namespace aloha::intelligence
