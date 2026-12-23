// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §10 — bookmarks, favourites, a hashtag and a list are all the same
// thing: a paged list of statuses behind a route, with a title. FeedController
// is the wrong home for them because it is keyed on a FeedMode and owns a
// store-backed cache with gap merging; these page forward and stop.

#include "aloha/network/ApiClient.h"
#include "aloha/ui/TimelineModel.h"

#include <QObject>

namespace aloha::ui {

class EndpointFeed : public QObject {
    Q_OBJECT

    Q_PROPERTY(TimelineModel* model READ model CONSTANT)
    Q_PROPERTY(QString title READ title NOTIFY stateChanged)
    Q_PROPERTY(QString subtitle READ subtitle NOTIFY stateChanged)
    Q_PROPERTY(bool open READ open NOTIFY stateChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(bool exhausted READ exhausted NOTIFY stateChanged)

public:
    explicit EndpointFeed(QObject* parent = nullptr);

    void setClient(network::ApiClient*);

    [[nodiscard]] TimelineModel* model() { return &model_; }
    [[nodiscard]] QString title() const { return title_; }
    [[nodiscard]] QString subtitle() const { return subtitle_; }
    [[nodiscard]] bool open() const { return open_; }
    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] bool exhausted() const { return exhausted_; }

    void show(const network::Endpoint&, const QString& title,
              const QString& subtitle = {});

    Q_INVOKABLE void showBookmarks();
    Q_INVOKABLE void showFavourites();
    Q_INVOKABLE void showHashtag(const QString& tag);
    Q_INVOKABLE void showList(const QString& listId, const QString& listTitle);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void loadOlder();
    Q_INVOKABLE void close();

Q_SIGNALS:
    void stateChanged();
    /// A feed was asked for: the shell brings it to the front.
    void opened();

private:
    void fetch(bool atHead);
    void setState(bool loading, const QString& error);

    network::ApiClient* client_ = nullptr;
    network::Endpoint source_;
    TimelineModel model_;
    QUrl nextCursor_;
    /// For a route without a Link header (Endpoint::Paging).
    QString lastId_;
    int loaded_ = 0;
    QString title_;
    QString subtitle_;
    QString error_;
    bool open_ = false;
    bool loading_ = false;
    bool exhausted_ = false;
    bool fetching_ = false;
    int generation_ = 0;
};

}  // namespace aloha::ui
