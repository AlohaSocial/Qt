// SPDX-License-Identifier: MIT
#pragma once

// 05 §4 — a C++ QAbstractListModel behind a QML ListView with reuseItems.
// No QML ListModel, no JavaScript array driving a view: a model that
// recomputes its whole contents is the Qt equivalent of the ForEach-over-a-
// recomputed-array the Apple document forbids, and it drops the same frames.
//
// Formatting — relative times, compact counts, the StyledText string — is
// computed here and exposed as a role, because a delegate that calls a JS
// function per binding evaluation is a dropped frame at 120 Hz.

#include "aloha/html/Parser.h"
#include "aloha/models/Status.h"

#include <QAbstractListModel>

#include <optional>

namespace aloha::ui {

class TimelineModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role {
        IdRole = Qt::UserRole + 1,
        AuthorNameRole,
        HandleRole,
        AvatarUrlRole,
        AvatarInitialsRole,
        AvatarHueRole,
        TimeAgoRole,
        ContentStyledRole,
        ContentPlainRole,
        SpoilerTextRole,
        HasContentWarningRole,
        BoostedByRole,
        InReplyToRole,
        RepliesCountRole,
        ReblogsCountRole,
        FavouritesCountRole,
        FavouritedRole,
        RebloggedRole,
        BookmarkedRole,
        AttachmentCountRole,
        AttachmentAltRole,
        AttachmentUrlRole,
        AttachmentBlurHashRole,
        AttachmentAspectRole,
        AttachmentIsVideoRole,
        AttachmentsRole,
        ContentKindRole,
        SensitiveRole,
        IsGapMarkerRole,
        AccountIdRole,
        /// The post's own public URL, for Copy Link and Open in Browser.
        StatusUrlRole,
        LanguageRole,
        /// 05 §4 — the poll, as a map the delegate can draw without knowing
        /// the model's internals: id, options, voted, expired, multiple,
        /// votesCount, ownVotes.
        PollRole,
        /// 10 §4 — set while a translation is showing, so the row can draw
        /// the attribution line and the undo.
        TranslationAttributionRole,
    };

    explicit TimelineModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    void setStatuses(QList<models::Status>);
    /// Appends without resetting, for a list that pages downwards rather than
    /// merging through the store — a profile, a search result, a list of
    /// favourites. A reset here would scroll the view back to the top on
    /// every page, which is the classic infinite-scroll bug.
    void appendStatuses(const QList<models::Status>&);

    /// Optimistic local action: writes immediately, to be reconciled
    /// against the server's response — 08 §8 rule 5. Row-based, for tests
    /// and for the model's own use; the UI acts by status id through
    /// SessionController, which keeps every list showing the post in step.
    void toggleFavourite(int row);
    void toggleReblog(int row);
    void toggleBookmark(int row);

    /// The three per-reader flags a post action changes.
    enum class Interaction { Favourite, Boost, Bookmark };
    /// Sets a flag on every row showing `statusId` (a boost row counts as
    /// showing the post it boosts), moving the count with it. Idempotent: a
    /// row already in that state is left alone, so a revert after a failed
    /// request restores exactly what was there. Returns whether any row
    /// holds the post.
    bool setInteraction(const QString& statusId, Interaction, bool on);
    /// The flag as this model shows it, or nullopt when no row holds it.
    [[nodiscard]] std::optional<bool> interaction(const QString& statusId,
                                                  Interaction) const;
    /// The post a row shows (the boosted one for a boost), by id.
    [[nodiscard]] std::optional<models::Status> statusById(const QString& statusId) const;
    /// The post carrying this poll, if a row shows it.
    [[nodiscard]] std::optional<models::Status> statusWithPoll(const QString& pollId) const;
    /// Replaces the poll on every row showing a post that carries it.
    void setPoll(const models::Poll&);

    Q_INVOKABLE [[nodiscard]] QString statusIdAt(int row) const;
    /// The attachment set for a row, in the shape 06 §8's viewer takes.
    Q_INVOKABLE [[nodiscard]] QVariantList attachmentsAt(int row) const;
    Q_INVOKABLE [[nodiscard]] QString authorNameAt(int row) const;
    [[nodiscard]] bool isFavouritedAt(int row) const;
    [[nodiscard]] bool isRebloggedAt(int row) const;
    [[nodiscard]] QString accountIdAt(int row) const;

    /// 05 §5 — the parser resolved every link at parse time, so a click
    /// looks the target up rather than re-parsing a URL. Returns
    /// {kind, url, accountId, acct, tag}.
    Q_INVOKABLE [[nodiscard]] QVariantMap linkTargetAt(int row,
                                                       const QString& href) const;
    /// The same, addressed by the status a row shows rather than its index,
    /// so the answer does not depend on which list the click came from.
    [[nodiscard]] QVariantMap linkTarget(const QString& statusId,
                                         const QString& href) const;

    /// 10 §4 — replaces the rendered body in place, keeping the original so
    /// the undo is exact rather than a re-fetch.
    void setTranslation(const QString& statusId, const QString& content,
                        const QString& attribution);
    void clearTranslation(const QString& statusId);
    [[nodiscard]] int indexOfStatus(const QString& statusId) const;

Q_SIGNALS:
    void countChanged();

private:
    struct Row {
        models::Status status;
        html::RichText rich;
        QString initials;
        int     hue = 0;
        /// 10 §4 — the translated body and its attribution, held alongside
        /// the original rather than overwriting it. Never persisted: a
        /// translation is not the post.
        QString translatedStyled;
        QString translationAttribution;
    };

    [[nodiscard]] const models::Status& displayed(const Row&) const;
    void rebuild(Row&) const;

    QList<Row> rows_;
};

/// Relative time, the one place it is formatted. Exposed for tests.
[[nodiscard]] QString relativeTime(const QDateTime& when, const QDateTime& now);
/// 05 §4 — counts are hidden when zero, and compact above a thousand.
[[nodiscard]] QString compactCount(int n);

}  // namespace aloha::ui
