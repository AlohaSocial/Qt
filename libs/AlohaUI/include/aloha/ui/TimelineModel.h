// SPDX-License-Identifier: GPL-3.0-or-later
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
#include "aloha/models/Filter.h"
#include "aloha/models/Status.h"

#include <QAbstractListModel>
#include <QSet>

#include <functional>
#include <memory>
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
        EventRole,
        /// 05 §4 — the poll, as a map the delegate can draw without knowing
        /// the model's internals: id, options, voted, expired, multiple,
        /// votesCount, ownVotes.
        PollRole,
        /// 10 §4 — set while a translation is showing, so the row can draw
        /// the attribution line and the undo.
        TranslationAttributionRole,

        // ---- G32: rich rendering. -----------------------------------------
        /// The display name as StyledText, with the account's custom emoji.
        AuthorNameStyledRole,
        /// "Automated account" — a small badge beside the name.
        AuthorBotRole,
        /// public | unlisted | private | direct, as the server spelled it.
        VisibilityRole,
        /// The edited mark; a click opens the edit history (G37).
        EditedRole,
        /// "Edited <date>", absolute, for the thread footer.
        EditedAtTextRole,
        /// The moment of posting in full, for the thread footer.
        CreatedAtTextRole,
        PinnedRole,
        /// The conversation is muted: the menu says Unmute.
        MutedRole,
        /// 05 §4 — one context line: boost, else pinned, else reply.
        /// "boost" | "pinned" | "reply" | "interest" (why For you shows it) |
        /// "" and its words.
        ContextKindRole,
        ContextTextRole,
        /// The link card as {url, title, description, host, image, blurHash,
        /// aspect}; absent when the post has media or no card.
        CardRole,
        /// The quoted post as a map the row draws without knowing the model:
        /// {state, statusId, authorName, handle, avatarUrl, avatarInitials,
        /// avatarHue, timeAgo, contentStyled, spoilerText, hasContentWarning,
        /// mediaUrl, mediaBlurHash, sensitive, notice}. state is "shown",
        /// "loading" (the row asks the session for it) or "notice".
        QuoteRole,
        /// "via <name>" and where it links, for the thread footer.
        ApplicationRole,
        ApplicationUrlRole,
        /// "Links in This Post": every web link in the body, [{url, title}].
        LinksRole,
        /// The counts as numbers, for "Liked by %n people" under an opened
        /// post, where the compact text cannot be pluralised.
        FavouritesNumberRole,
        ReblogsNumberRole,
        /// G15 — "You're caught up" is drawn above this row: it shows the
        /// post the read marker stood on when the visit began, and a newer
        /// post sits above it.
        CaughtUpAboveRole,
        /// G78 — "warn" (folded, "Show anyway"), "hide" (not drawn) or ""
        /// when none of the person's filters matches in this list's context.
        FilterActionRole,
        FilterTitleRole,
        /// G21, G20, G22 — the first attachment's playable file (video, GIF,
        /// audio); empty for an image.
        VideoUrlRole,
        /// G34 — [{name, count, me, url}] (url for a custom emoji).
        ReactionsRole,
        /// What only Nextcloud Social says of the post (Status::social), as
        /// a map: place, tagged_people, interest, quote_approval, ….
        SocialRole,
    };

    /// G14 — one row as a list with gaps draws it: a post, or (gapId set)
    /// a "Load the posts in between" row.
    struct Entry {
        QString gapId = {};
        models::Status status = {};
        /// Set instead of the two above for a post the list has already and
        /// that has not changed (see knownEntries()): the row stays as it is.
        QString keep = {};
    };

    /// G16 — what My Feed leaves out. Boosts go when showBoosts is off.
    /// Replies go when showReplies is off, except a reply to the author's
    /// own post (a thread) and a reply to the reader, as Mastodon's own
    /// column setting does.
    struct FeedFilter {
        bool showBoosts  = true;
        bool showReplies = true;
        QString readerAccountId;

        friend bool operator==(const FeedFilter&, const FeedFilter&) = default;
    };
    [[nodiscard]] static bool passes(const FeedFilter&, const models::Status&);

    explicit TimelineModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    void setStatuses(QList<models::Status>);
    /// G14 — replaces the contents by telling the view what moved: rows
    /// that stay are updated in place, new ones inserted, gone ones
    /// removed. A reset would throw away the reader's scroll position on
    /// every refresh. Falls back to a reset only if the order of rows that
    /// stay has changed. The feed filter applies.
    void setEntries(const QList<Entry>&);
    /// The timeline ids setEntries() can be given as `keep`: every post this
    /// list shows or has left out by the feed filter, except those that are,
    /// boost or quote one of `changed`.
    [[nodiscard]] QSet<QString> knownEntries(const QSet<QString>& changed) const;
    /// Applies to the next setEntries; the caller sets the entries again.
    void setFeedFilter(const FeedFilter& filter);
    /// The relative times are read again. Called once a minute.
    void refreshTimes();
    /// G78 — the person's filters, matched against every row in `context`
    /// (Home, a public timeline, a thread, a profile). Cached and offline
    /// rows are filtered too, which the server's per-request results
    /// cannot do.
    void setFilters(const QList<models::FilterV2>& filters);
    /// Every post in order (not the gap rows).
    [[nodiscard]] QList<models::Status> statuses() const;
    void setFilterContext(models::FilterContext context);
    [[nodiscard]] const FeedFilter& feedFilter() const { return filter_; }
    /// G15 — the post the home read marker stood on at the start of the
    /// visit (its timeline id: a boost's own id). Empty for none.
    void setCaughtUpId(const QString&);
    [[nodiscard]] QString caughtUpId() const { return caughtUpId_; }
    /// The gap marker a row stands for, or empty for a post.
    Q_INVOKABLE [[nodiscard]] QString gapIdAt(int row) const;
    /// The timeline id (a boost's own id) of the first post at or below
    /// `row`, skipping gap rows: what the read marker is set to.
    Q_INVOKABLE [[nodiscard]] QString entryIdFrom(int row) const;
    /// The timeline ids of the rows, in order (gaps included as their
    /// marker ids). For tests and for counting.
    [[nodiscard]] QStringList entryIds() const;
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

    /// Applies a change to every row showing `statusId` (a boost counts as
    /// showing the post it boosts) and redraws them. Returns whether any row
    /// holds it. For a mute, a pin or a fresher card — 08 §8 rule 5.
    bool modifyStatus(const QString& statusId,
                      const std::function<void(models::Status&)>& change);
    /// Replaces the post wherever it shows, keeping a boost's wrapper and a
    /// quote fetched for it earlier.
    bool replaceStatus(const models::Status&);
    /// 08 §8 rule 3 — a deleted post leaves every list, with the boosts of
    /// it. Returns the rows removed.
    int removeStatus(const QString& statusId);
    /// Why For you shows a post, from the server's `interest`: {reason, tags}.
    [[nodiscard]] static QString interestReason(const QJsonObject& interest);
    /// The post a row holds, and one taken out put back where it was.
    [[nodiscard]] std::optional<models::Status> statusAt(int row) const;
    void restoreStatus(int row, const models::Status& status) { insertStatuses(row, {status}); }
    /// 11 §1 — after a block or a mute: the account's posts and the boosts
    /// it made leave the list at once.
    int removeAuthor(const QString& accountId);
    /// G32 — a quoted post fetched because the row had only its id. Fills
    /// every row quoting it; `std::nullopt` marks the fetch as failed so the
    /// row stops asking and says the post is not available.
    void setQuote(const QString& quotedId, const std::optional<models::Status>& quoted);
    /// The quoted post's id, where the row has only that and has not asked
    /// yet; empty otherwise.
    [[nodiscard]] QString pendingQuoteId(const QString& statusId) const;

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
    Q_INVOKABLE [[nodiscard]] int indexOfStatus(const QString& statusId) const;

Q_SIGNALS:
    void countChanged();

protected:
    struct Row {
        models::Status status;
        html::RichText rich;
        QString initials;
        int     hue = 0;
        QString authorStyled;
        /// 10 §4 — the translated body and its attribution, held alongside
        /// the original rather than overwriting it. Never persisted: a
        /// translation is not the post.
        QString translatedStyled;
        QString translationAttribution;
        /// G32 — the quoted post when the payload carried only its id and
        /// the session fetched it; and its parsed body either way.
        std::shared_ptr<const models::Status> fetchedQuote;
        html::RichText quoteRich;
        bool quoteFailed = false;
        /// G78 — the strongest matching filter's action and title.
        QString filterAction;
        QString filterTitle;
        /// G14 — set for a gap row, which has no status.
        QString gapId;
    };

    [[nodiscard]] const models::Status& displayed(const Row&) const;
    void rebuild(Row&) const;
    [[nodiscard]] Row makeRow(const models::Status&) const;
    /// Inserts without a reset, for the thread's "Show N more replies".
    void insertStatuses(int position, const QList<models::Status>&);
    /// Called before a row leaves, so a subclass keeps its own per-row data
    /// in step.
    virtual void aboutToRemoveRow(int) {}
    void removeRowAt(int row);

    QList<Row> rows_;

private:
    [[nodiscard]] static QString keyOf(const Row&);
    [[nodiscard]] int caughtUpRow() const;
    void applyFilters(Row&) const;
    /// Takes a fresher copy into the row; redraws it only if it differs.
    void updateRow(qsizetype row, const models::Status& fresh);
    FeedFilter filter_;
    /// What the feed filter left out of the last entries, so it does not
    /// have to be read again to be left out again.
    QSet<QString> filteredOut_;
    QString caughtUpId_;
    QList<models::FilterV2> filters_;
    models::FilterContext filterContext_ = models::FilterContext::HomeTimeline;
};

/// Relative time, the one place it is formatted. Exposed for tests.
[[nodiscard]] QString relativeTime(const QDateTime& when, const QDateTime& now);

/// A post's media as MediaGrid and the viewer take them: [{url, preview,
/// blurHash, aspect, description, isVideo, kind}].
[[nodiscard]] QVariantList attachmentMaps(const QList<models::MediaAttachment>&);
/// The full local date and time, for the thread footer and edit history.
[[nodiscard]] QString absoluteTime(const QDateTime& when);
/// 05 §4 — counts are hidden when zero, and compact above a thousand.
[[nodiscard]] QString compactCount(int n);

}  // namespace aloha::ui
