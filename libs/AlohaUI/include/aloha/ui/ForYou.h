// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// "For you" as the reader shapes it: whether the server learns from reading,
// the notice that says so, "Show fewer like this" with its undo, and the
// reading signals it learns from — which posts were opened, which were
// scrolled straight past. Signals go to the reader's own server only, and
// nothing is even timed unless that server says it learns from them.

#include "aloha/models/Status.h"

#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

namespace aloha::ui {

class ServerPages;
class TimelineModel;

class ForYou : public QObject {
    Q_OBJECT
    /// {enabled, learning, paused, instancePaused, languages, noticeAcknowledged,
    /// active}, or empty while nothing is known.
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)
    /// The reader has not been told yet what For you learns from.
    Q_PROPERTY(bool noticeWanted READ noticeWanted NOTIFY settingsChanged)
    Q_PROPERTY(bool learningOff READ learningOff NOTIFY settingsChanged)
    /// A post was just taken out of the feed and can still be brought back.
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY canUndoChanged)

public:
    /// The server takes no more than this many in one request, and thirty
    /// requests a minute.
    static constexpr int kMaxSignals = 100;
    static constexpr int kSignalIntervalMs = 20 * 1000;
    /// On screen for less than this, a post was scrolled past.
    static constexpr int kSkipBelowMs = 500;
    static constexpr int kUndoMs = 6 * 1000;

    explicit ForYou(ServerPages* pages);

    /// The list For you is read in.
    void setModel(TimelineModel* model) { model_ = model; }
    /// Another account: what was collected is the last one's and goes.
    void reset();

    [[nodiscard]] QVariantMap settings() const { return settings_; }
    [[nodiscard]] bool noticeWanted() const;
    [[nodiscard]] bool learningOff() const;
    [[nodiscard]] bool canUndo() const { return !hidden_.isEmpty(); }

    /// Asks the server how things stand; quiet when it has no For you.
    Q_INVOKABLE void refresh();
    /// What an answer of the settings page said, so nothing is asked twice.
    Q_INVOKABLE void adopt(const QVariantMap& state);
    Q_INVOKABLE void acknowledge(bool learn);
    Q_INVOKABLE void showFewer(const QString& statusId);
    Q_INVOKABLE void undo();

    /// A post was opened on its own.
    void opened(const QString& statusId);
    /// The rows now on screen, first to last, as the list scrolls.
    Q_INVOKABLE void onScreen(int first, int last, const QString& source);
    /// Sends what was collected; on its own every twenty seconds.
    void flush();
    [[nodiscard]] qsizetype collected() const { return signals_.size(); }

Q_SIGNALS:
    void settingsChanged();
    void canUndoChanged();

private:
    struct Hidden {
        int row = 0;
        models::Status status;
    };

    [[nodiscard]] bool learns() const { return settings_.value(QStringLiteral("active")).toBool(); }
    void record(const QString& statusId, const QString& kind, const QString& context);
    void forgetHidden();

    ServerPages* pages_;
    TimelineModel* model_ = nullptr;
    QVariantMap settings_;
    QList<Hidden> hidden_;
    QString hiddenId_;
    QTimer undoTimer_;
    QTimer signalTimer_;
    QJsonArray signals_;
    QElapsedTimer clock_;
    /// The posts on screen and since when.
    QHash<QString, qint64> seen_;
    QString source_;
};

}  // namespace aloha::ui
