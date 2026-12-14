// SPDX-License-Identifier: MIT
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

    void configure(const models::ServerCapabilities&, store::TimelineRepository*,
                   const QString& accountId, bool signedIn);
    void clear();

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void loadOlder();

Q_SIGNALS:
    void stateChanged();

private:
    void fetchPage(bool atHead);
    void runOverFetch(bool atHead, const QUrl& cursor, int pagesSoFar,
                      QList<models::Status> collected);
    [[nodiscard]] network::Endpoint buildEndpoint(bool atHead) const;
    void publish(QList<models::Status>, bool atHead, bool pageWasFull);
    void setState(bool loading, const QString& text);

    models::FeedMode mode_;
    network::ApiClient* client_ = nullptr;
    store::TimelineRepository* repo_ = nullptr;
    TimelineModel model_;
    models::ServerCapabilities capabilities_;
    QString accountId_;
    QString timelineKey_;
    QString statusText_;
    bool available_ = true;
    bool loading_ = false;
    bool sparse_ = false;
    bool signedIn_ = false;
    bool fetching_ = false;
};

}  // namespace aloha::ui
