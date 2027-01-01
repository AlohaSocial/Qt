// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 06 §1 — each mode owns its own timeline key and cache, its own source
// selection and its own layout. This drives one of them.

#include "aloha/models/FeedSource.h"
#include "aloha/network/ApiClient.h"
#include "aloha/store/TimelineRepository.h"
#include "aloha/ui/TimelineModel.h"

#include <QElapsedTimer>
#include <QObject>
#include <QUrl>

#include <optional>

namespace aloha::ui {

class FeedController : public QObject {
    Q_OBJECT

    Q_PROPERTY(TimelineModel* model READ model CONSTANT)
    Q_PROPERTY(bool available READ available NOTIFY stateChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(bool sparse READ sparse NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    /// 05 §11 — the last request never reached the server; what shows is the
    /// cache.
    Q_PROPERTY(bool offline READ offline NOTIFY stateChanged)
    /// What the server said when it refused; empty when all went well.
    Q_PROPERTY(QString errorText READ errorText NOTIFY stateChanged)
    /// There is nothing older to load.
    Q_PROPERTY(bool exhausted READ exhausted NOTIFY stateChanged)
    /// The last search read as many of the server's posts as it may at once
    /// and found nothing for this mode: whether to go on is the reader's.
    Q_PROPERTY(bool canLookFurther READ canLookFurther NOTIFY stateChanged)
    Q_PROPERTY(QString modeName READ modeName CONSTANT)
    /// G12 — whose posts the mode is drawn from: "home" (My Feed), "local"
    /// or "federated" (Global).
    Q_PROPERTY(QString source READ source NOTIFY sourceChanged)
    /// [{key, name, description}] — what this reader on this server can
    /// choose from. One entry means there is nothing to choose.
    Q_PROPERTY(QVariantList sourceChoices READ sourceChoices NOTIFY stateChanged)

public:
    FeedController(models::FeedMode, network::ApiClient*, QObject* parent = nullptr);

    [[nodiscard]] TimelineModel* model() { return &model_; }
    [[nodiscard]] bool available() const { return available_; }
    [[nodiscard]] bool loading() const { return loading_; }
    /// 06 §2 — the mode's empty state says, once, that this server cannot
    /// narrow and results may be sparse.
    [[nodiscard]] bool sparse() const { return sparse_; }
    [[nodiscard]] QString statusText() const { return statusText_; }
    [[nodiscard]] bool offline() const { return offline_; }
    [[nodiscard]] QString errorText() const { return errorText_; }
    [[nodiscard]] bool exhausted() const { return exhausted_; }
    [[nodiscard]] bool canLookFurther() const
    { return foundNothing_ && !exhausted_ && !loading_; }
    [[nodiscard]] QString timelineKey() const { return timelineKey_; }
    /// How many cached rows the list shows at most; it grows with reading.
    [[nodiscard]] int shownLimit() const { return shownLimit_; }
    [[nodiscard]] QString modeName() const;
    [[nodiscard]] models::FeedMode mode() const { return mode_; }

    /// `preferredSource` is the reader's last choice for this mode; one
    /// that is not available (My Feed signed out, a feed the server
    /// switched off) falls back to the first that is.
    /// `frozen`: an expired sign-in — the mode shows its cache and asks
    /// the server nothing, which without a token would read it as a guest.
    void configure(const models::ServerCapabilities&, store::TimelineRepository*,
                   const QString& accountId, bool signedIn,
                   const QString& preferredSource = {}, bool frozen = false);
    void clear();

    [[nodiscard]] QString source() const { return source_; }
    [[nodiscard]] QVariantList sourceChoices() const;
    /// Switches source: the mode shows that source's cache at once and
    /// refreshes it. Emits sourceChanged, which the session stores.
    Q_INVOKABLE void setSource(const QString& source);

    /// G12 — the sources a reader can pick from, in the web app's order,
    /// with its names and its "About this feed" sentences.
    [[nodiscard]] static QVariantList sourceChoicesFor(const models::ServerCapabilities&,
                                                       bool signedIn);
    /// The first available of `preferred`, then My Feed, Local, Global.
    [[nodiscard]] static QString resolveSource(const models::ServerCapabilities&,
                                               bool signedIn, const QString& preferred);
    /// The cache key part for a source: "home", "public:local",
    /// "public:federated".
    [[nodiscard]] static bool sourceAvailable(const models::ServerCapabilities&, const QString& key, bool signedIn);
    static QString sourceKey(const QString& source);
    /// The route for a source, narrowed.
    [[nodiscard]] static network::Endpoint sourceEndpoint(const QString& source,
                                                          network::TimelineNarrowing = {});

    /// The newest page, joined to the cache as My Feed's is: 08 §8.
    Q_INVOKABLE void refresh();
    /// What comes under the last row: more of the cache, the posts missing
    /// from it, then older ones from the server.
    Q_INVOKABLE void loadOlder();
    /// The computer slept or the network changed: a request under way is
    /// given up, and a mode that had been read is read again.
    void resume();

Q_SIGNALS:
    void stateChanged();
    void sourceChanged();
    /// The reader picked a source (not a fallback): worth remembering.
    void sourceChosen(const QString& source);

private:
    /// Which part of the timeline a search is for.
    enum class Part {
        Head,   ///< the newest posts, down to the cache
        Gap,    ///< the posts missing under the shown rows
        Tail,   ///< under the oldest cached post
    };
    /// One search: up to FeedSource::kMaxUpstreamPages of the server's pages
    /// where the mode has to pick its posts out itself, one page otherwise.
    struct Search {
        Part part = Part::Head;
        QString gapId;
        /// The cached post it is on its way to; reaching it closes the hole.
        QString downTo;
        int pages = 0;
        QList<models::Status> found;
    };
    void start(Search, const QUrl& from);
    void read(const network::Endpoint&, Search);
    void read(const QUrl&, Search);
    void adopt(const network::Result<network::Paginated<models::Status>>&, Search);
    void finish(const Search&, bool met, bool more, const QUrl& next);
    void failed(const network::ApiError&);
    [[nodiscard]] network::Endpoint endpoint() const;
    [[nodiscard]] QString cacheKey() const;
    [[nodiscard]] bool picksLocally() const;
    [[nodiscard]] bool ranked() const { return source_ == QLatin1String("interests"); }
    void setState(bool loading, const QString& text);
    /// Shows what the cache holds down to the first hole: a grid has no row
    /// to say that posts are missing, so loadOlder() fills it on the way.
    void showCache(const std::optional<QSet<QString>>& changed = std::nullopt);
    [[nodiscard]] QString countText() const;
    void startOver();

    models::FeedMode mode_;
    network::ApiClient* client_ = nullptr;
    store::TimelineRepository* repo_ = nullptr;
    TimelineModel model_;
    models::ServerCapabilities capabilities_;
    QString accountId_;
    QString timelineKey_;
    QString source_ = QStringLiteral("federated");
    QString statusText_;
    bool available_ = true;
    bool configured_ = false;
    bool loading_ = false;
    bool sparse_ = false;
    bool signedIn_ = false;
    bool fetching_ = false;
    bool offline_ = false;
    bool exhausted_ = false;
    bool foundNothing_ = false;
    /// The mode has been asked for since the account or source changed.
    bool wanted_ = false;
    QString errorText_;
    int shownLimit_ = 0;
    /// Where the last search stopped, for the next one to go on from, and the
    /// row it was looking below ("" while it looked for the newest).
    QUrl resumeAt_;
    QString resumeUnder_;
    QElapsedTimer olderFailed_;
    bool frozen_ = false;
    /// Bumped by configure(), clear() and setSource(): a page for the previous account
    /// or source is dropped rather than cached under this one.
    int generation_ = 0;
};

}  // namespace aloha::ui
