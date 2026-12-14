// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G37 / 05 §5 — every version of an edited post, oldest first as the web
// app lists them ("As first posted", then each "Edited"), each later version
// drawn as a diff against the one before it: added words bold, removed
// words struck through. GET /api/v1/statuses/:id/history.

#include "aloha/models/Status.h"
#include "aloha/network/ApiClient.h"

#include <QAbstractListModel>

namespace aloha::ui {

class EditHistoryModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    /// What to say when there is nothing to list, or empty while loading or
    /// when there is something.
    Q_PROPERTY(QString emptyText READ emptyText NOTIFY stateChanged)

public:
    enum Role {
        LabelRole = Qt::UserRole + 1,
        TimeTextRole,
        /// The version's words as StyledText, with the changes since the
        /// version before marked.
        ContentStyledRole,
        ContentPlainRole,
        SpoilerTextRole,
        /// One line per attachment: its description, or that it has none.
        MediaRole,
        /// The poll's options as they read in this version.
        PollOptionsRole,
    };

    explicit EditHistoryModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex&, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    void setClient(network::ApiClient*);
    /// `markedEdited`: the post carries edited_at, so an empty history is the
    /// server not keeping one rather than the post never having changed.
    void load(const QString& statusId, bool markedEdited);
    Q_INVOKABLE void reload();
    void clear();

    /// Versions as the server sent them, for a test or a caller with them
    /// already in hand.
    void setVersions(QList<models::StatusEdit>);

    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] QString emptyText() const;

    /// Word-level difference of two plain texts as StyledText: what `after`
    /// added in bold, what it removed from `before` struck through, the rest
    /// as it was. Line breaks become <br>. Exposed for tests.
    [[nodiscard]] static QString diffStyled(const QString& before, const QString& after);

Q_SIGNALS:
    void countChanged();
    void stateChanged();

private:
    struct Version {
        models::StatusEdit edit;
        QString plain;
        QString styled;
    };

    void setState(bool loading, const QString& error);

    network::ApiClient* client_ = nullptr;
    QString statusId_;
    bool markedEdited_ = false;
    QList<Version> versions_;
    bool loading_ = false;
    QString error_;
    int generation_ = 0;
};

}  // namespace aloha::ui
