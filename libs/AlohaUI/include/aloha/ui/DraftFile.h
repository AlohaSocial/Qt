// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G104 — one draft as it is kept in the account's own Nextcloud, and what a
// sync decides about it. The format is the Apple app's (its DraftSyncFile,
// docs/14 §7 there) and has to stay so, since both write to one folder:
// `Aloha Social/Drafts/<ID>.json`, a JSON file for each draft, and in place
// of a deleted one a tombstone, so that a device which was away learns of
// the deletion rather than putting the draft back.
//
// Pure: drafts, files and what was last agreed go in, a list of steps comes
// out. DraftSync carries them out.

#include "aloha/store/DraftRepository.h"

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <optional>

namespace aloha::ui {

struct DraftFile {
    /// Lower case, as ids are here; in the file and its name upper case.
    QString id;
    /// When it was last changed — or for a tombstone, deleted.
    QDateTime stamp;
    bool deleted = false;
    /// The `draft` object, every field in it, known here or not.
    QJsonObject content;

    /// The id a file name stands for; empty for a file that is no draft.
    [[nodiscard]] static QString idFromName(const QString& name);
    [[nodiscard]] QString name() const;
    /// Nothing for a file of a newer format, or one that will not read:
    /// neither is this app's to import or to write over.
    [[nodiscard]] static std::optional<DraftFile> read(const QByteArray& bytes);
    /// What this app wrote before it followed the Apple app's format.
    [[nodiscard]] static std::optional<DraftFile> readEarlier(const QByteArray& bytes);
    [[nodiscard]] QByteArray write() const;

    /// The draft here as a file. `known` is the content last seen for it: the
    /// fields this app has no place for travel on unchanged.
    [[nodiscard]] static DraftFile of(const store::Draft& draft, const QJsonObject& known);
    /// The file as a draft here. `mine` is the one it replaces, if any, for
    /// what the file does not say: a picture's preview, who is replied to.
    [[nodiscard]] store::Draft draft(const QString& accountId, const std::optional<store::Draft>& mine) const;
    /// The same words and choices, whenever and wherever they were made.
    [[nodiscard]] bool saysTheSameAs(const DraftFile& other) const;
};

/// What this device and the folder last agreed on about one draft. Without
/// it a deletion here looks like a draft never uploaded, and an edit on one
/// side cannot be told from an edit on both.
struct DraftAgreed {
    QDateTime stamp;
    bool deleted = false;
    QString etag;
    QJsonObject content;
    friend bool operator==(const DraftAgreed&, const DraftAgreed&) = default;
};
using DraftLedger = QHash<QString, DraftAgreed>;

struct DraftRemote {
    QString etag;
    /// None when it was not fetched, its etag being the one agreed on.
    std::optional<DraftFile> file;
};

struct DraftStep {
    enum class Kind { SaveHere, DeleteHere, Upload, RemoveThere, Remember };
    Kind kind = Kind::Remember;
    QString id;
    store::Draft draft;            // SaveHere
    QDateTime expected;            // SaveHere, DeleteHere: as it was when this was decided
    DraftFile file;                // Upload; SaveHere and DeleteHere: what is agreed on after
    QString etag;
    std::optional<DraftAgreed> agreed;  // Remember
};

/// Everything about one draft. In order; the first that fails ends it, so a
/// copy that could not be kept is never followed by writing over the original.
using DraftSteps = QList<DraftStep>;

/// The rules, in the order they matter: text is never lost silently (two
/// devices that changed one draft differently both keep their words, the
/// older as a copy beside it; an edit outweighs a deletion); the newest wins
/// where only one side changed; deletions travel, but only to a draft that
/// did not change since.
[[nodiscard]] QList<DraftSteps> planDraftSync(const QList<store::Draft>& here,
                                              const QHash<QString, DraftRemote>& there,
                                              const DraftLedger& ledger, const QString& accountId,
                                              const QDateTime& now);

}  // namespace aloha::ui
