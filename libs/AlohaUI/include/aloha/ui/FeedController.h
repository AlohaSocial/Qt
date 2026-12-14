// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 06 §1 — each mode owns its own timeline key and cache, its own source
// selection and its own layout. This drives one of them.

#include "aloha/models/FeedSource.h"
#include "aloha/network/ApiClient.h"
#include "aloha/store/TimelineRepository.h"
#include "aloha/ui/TimelineModel.h"

#include <QObject>

namespace aloha::ui {

class FeedController : public QObject {
    Q_OBJECT

    Q_PROPERTY(TimelineModel* model READ model CONSTANT)
    Q_PROPERTY(bool available READ available NOTIFY stateChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(bool sparse READ sparse NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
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

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void loadOlder();

Q_SIGNALS:
    void stateChanged();
    void sourceChanged();
    /// The reader picked a source (not a fallback): worth remembering.
    void sourceChosen(const QString& source);

private:
    void fetchPage(bool atHead);
    void runOverFetch(bool atHead, const QUrl& cursor, int pagesSoFar,
                      QList<models::Status> collected);
    [[nodiscard]] network::Endpoint buildEndpoint(bool atHead) const;
    void publish(QList<models::Status>, bool atHead, bool pageWasFull);
    void setState(bool loading, const QString& text);
    /// What the cache holds for the source, shown without a request.
    void showCache();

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
    bool loading_ = false;
    bool sparse_ = false;
    bool signedIn_ = false;
    bool fetching_ = false;
    bool frozen_ = false;
    /// Bumped by configure() and clear(): a page for the previous account
    /// or source is dropped rather than cached under this one.
    int generation_ = 0;
};

}  // namespace aloha::ui
