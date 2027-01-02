// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §8 — one field, three kinds of result, and a discovery surface behind it
// when the field is empty. Search is debounced rather than fired per
// keystroke: /api/v2/search with resolve=true can hit the network twice on a
// remote handle, and typing "@alice@example.social" would do it nineteen times.

#include "aloha/models/Status.h"
#include "aloha/network/ApiClient.h"
#include "aloha/ui/AccountListModel.h"
#include "aloha/ui/TimelineModel.h"

#include <QAbstractListModel>
#include <QObject>
#include <QTimer>

namespace aloha::ui {

/// Hashtags, as both a search result and a trend. 05 §8 — Nextcloud Social's
/// history carries a single bucket and `accounts` is always 0, so no
/// sparkline is drawn and no participant count is claimed.
class TagListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role {
        NameRole = Qt::UserRole + 1,
        UrlRole,
        UsesRole,
        UsesTextRole,
        FollowingRole,
        PlottableRole,
    };

    explicit TagListModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex&, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    void setTags(QList<models::Tag>);
    [[nodiscard]] QList<models::Tag> tags() const { return tags_; }
    void clear();
    Q_INVOKABLE [[nodiscard]] QString nameAt(int row) const;

Q_SIGNALS:
    void countChanged();

private:
    QList<models::Tag> tags_;
};

class SearchController : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(bool hasResults READ hasResults NOTIFY stateChanged)
    /// True while the field is empty: the pane shows trends and suggestions
    /// rather than an empty result list.
    Q_PROPERTY(bool showingDiscovery READ showingDiscovery NOTIFY queryChanged)

    Q_PROPERTY(AccountListModel* accounts READ accounts CONSTANT)
    Q_PROPERTY(TagListModel* tags READ tags CONSTANT)
    Q_PROPERTY(TimelineModel* statuses READ statuses CONSTANT)
    Q_PROPERTY(TagListModel* trendingTags READ trendingTags CONSTANT)
    Q_PROPERTY(AccountListModel* suggestions READ suggestions CONSTANT)
    Q_PROPERTY(bool discoveryAvailable READ discoveryAvailable NOTIFY stateChanged)
    /// G73 — "all", "accounts", "hashtags" or "statuses". A single scope
    /// pages with loadMore().
    Q_PROPERTY(QString scope READ scope WRITE setScope NOTIFY stateChanged)
    Q_PROPERTY(bool canLoadMore READ canLoadMore NOTIFY stateChanged)
    /// G73 — what was searched for lately on this computer, newest first.
    Q_PROPERTY(QStringList recentSearches READ recentSearches NOTIFY recentsChanged)
    /// G73 — trending posts and links (G74 shows them too).
    Q_PROPERTY(TimelineModel* trendingStatuses READ trendingStatuses CONSTANT)
    /// [{url, title, description, image, provider}]
    Q_PROPERTY(QVariantList trendingLinks READ trendingLinks NOTIFY discoveryChanged)
    /// G74 — the profile directory.
    Q_PROPERTY(AccountListModel* directory READ directory CONSTANT)

public:
    explicit SearchController(QObject* parent = nullptr);

    void setClient(network::ApiClient*);
    /// The account that searches, by its local id. What was found, suggested
    /// and trending for the one before goes; what was searched for lately is
    /// each account's own.
    void setAccount(const QString& accountId, bool signedIn);

    [[nodiscard]] QString query() const { return query_; }
    void setQuery(const QString&);
    [[nodiscard]] bool searching() const { return searching_; }
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] bool hasResults() const;
    [[nodiscard]] bool showingDiscovery() const { return query_.trimmed().isEmpty(); }
    [[nodiscard]] bool discoveryAvailable() const { return discoveryAvailable_; }

    [[nodiscard]] AccountListModel* accounts() { return &accounts_; }
    [[nodiscard]] TagListModel* tags() { return &tags_; }
    [[nodiscard]] TimelineModel* statuses() { return &statuses_; }
    [[nodiscard]] TagListModel* trendingTags() { return &trendingTags_; }
    [[nodiscard]] AccountListModel* suggestions() { return &suggestions_; }

    /// Skips the debounce — the Return key means now.
    Q_INVOKABLE void searchNow();
    Q_INVOKABLE void clear();
    /// 05 §8 — trends and suggestions, loaded once per session rather than
    /// on every visit to an empty field.
    Q_INVOKABLE void loadDiscovery();

    [[nodiscard]] QString recentsKey() const;
    [[nodiscard]] QString scope() const { return scope_; }
    void setScope(const QString&);
    [[nodiscard]] bool canLoadMore() const
    {
        return scope_ != QLatin1String("all") && !searching_ && !exhausted_ && hasResults();
    }
    Q_INVOKABLE void loadMore();
    /// G73 — the same words, asking the server to fetch from other servers
    /// (resolve=true): a handle or a post's address it has not seen.
    Q_INVOKABLE void lookUpElsewhere();
    [[nodiscard]] QStringList recentSearches() const;
    Q_INVOKABLE void clearRecentSearches();
    [[nodiscard]] TimelineModel* trendingStatuses() { return &trendingStatuses_; }
    [[nodiscard]] QVariantList trendingLinks() const { return trendingLinks_; }
    [[nodiscard]] AccountListModel* directory() { return &directory_; }
    /// "active" or "new"; local for this server's people only.
    Q_INVOKABLE void loadDirectory(const QString& order, bool local);
    Q_INVOKABLE void loadMoreDirectory();
    Q_INVOKABLE void dismissSuggestion(int row);

Q_SIGNALS:
    void queryChanged();
    void stateChanged();
    /// A query that is plainly a hashtag or a handle routes straight there
    /// rather than through a result list with one row in it.
    void hashtagRequested(const QString& tag);
    void recentsChanged();
    void discoveryChanged();

private:
    void runSearch(bool resolve = false, int offset = 0);
    void remember(const QString& query);
    void setState(bool searching, const QString& error);

    network::ApiClient* client_ = nullptr;
    QTimer debounce_;
    QString query_;
    QString lastRun_;
    AccountListModel accounts_;
    TagListModel tags_;
    TimelineModel statuses_;
    TagListModel trendingTags_;
    AccountListModel suggestions_;
    QString error_;
    bool searching_ = false;
    bool signedIn_ = false;
    bool discoveryLoaded_ = false;
    QString accountId_;
    /// Counts up with every account; a late answer to another is dropped.
    int generation_ = 0;
    bool discoveryAvailable_ = false;
    QString scope_ = QStringLiteral("all");
    // Independent of discovery: changing the query or scope invalidates
    // outstanding search pages without discarding in-flight trends.
    int searchGeneration_ = 0;
    bool exhausted_ = false;
    TimelineModel trendingStatuses_;
    QVariantList trendingLinks_;
    AccountListModel directory_;
    QString directoryOrder_ = QStringLiteral("active");
    bool directoryLocal_ = false;
    int directoryOffset_ = 0;
};

}  // namespace aloha::ui
