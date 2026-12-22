// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/ForYou.h"

#include "aloha/network/SocialEndpoints.h"
#include "aloha/ui/ServerPages.h"
#include "aloha/ui/TimelineModel.h"

#include <QJsonObject>

#include <utility>

namespace aloha::ui {

namespace social = network::social;

ForYou::ForYou(ServerPages* pages) : QObject(pages), pages_(pages)
{
    clock_.start();
    undoTimer_.setSingleShot(true);
    undoTimer_.setInterval(kUndoMs);
    connect(&undoTimer_, &QTimer::timeout, this, &ForYou::forgetHidden);
    signalTimer_.setSingleShot(true);
    signalTimer_.setInterval(kSignalIntervalMs);
    connect(&signalTimer_, &QTimer::timeout, this, &ForYou::flush);
}

void ForYou::reset()
{
    settings_.clear();
    signals_ = {};
    seen_.clear();
    signalTimer_.stop();
    forgetHidden();
    Q_EMIT settingsChanged();
}

bool ForYou::noticeWanted() const
{
    return settings_.value(QStringLiteral("enabled")).toBool()
        && !settings_.value(QStringLiteral("noticeAcknowledged")).toBool();
}

bool ForYou::learningOff() const
{
    return settings_.value(QStringLiteral("enabled")).toBool()
        && !settings_.value(QStringLiteral("learning")).toBool();
}

void ForYou::refresh()
{
    if (!pages_->available()) {
        return;
    }
    connect(pages_->call(social::interests()), &ApiCall::finished, this, [this](bool ok, const QVariant& data) {
        if (ok) {
            adopt(data.toMap());
        }
    });
}

void ForYou::adopt(const QVariantMap& state)
{
    const QVariantMap settings = state.value(QStringLiteral("settings")).toMap();
    if (settings == settings_) {
        return;
    }
    settings_ = settings;
    if (!learns()) {
        signals_ = {};
        seen_.clear();
        signalTimer_.stop();
    }
    Q_EMIT settingsChanged();
}

void ForYou::acknowledge(bool learn)
{
    // Only what is asked to change is named: "Got it" leaves the learning
    // switch where the server has it.
    QVariantMap changes{{QStringLiteral("noticeAcknowledged"), true}};
    if (!learn) {
        changes.insert(QStringLiteral("learning"), false);
    }
    connect(pages_->call(social::setInterestSettings(changes)), &ApiCall::finished, this,
            [this](bool ok, const QVariant& data, const QString& error) {
                if (ok) {
                    adopt(data.toMap());
                } else {
                    Q_EMIT pages_->message(error);
                }
            });
}

void ForYou::showFewer(const QString& statusId)
{
    connect(pages_->call(social::lessLikeThis(statusId)), &ApiCall::finished, this,
            [this, statusId](bool ok, const QVariant&, const QString& error) {
                if (!ok) {
                    Q_EMIT pages_->message(error);
                    return;
                }
                forgetHidden();
                if (model_ == nullptr) {
                    return;
                }
                hidden_.clear();
                for (int row = 0; row < model_->rowCount(); ++row) {
                    if (const auto s = model_->statusAt(row); s && s->displayed().id == statusId) {
                        hidden_.append({row, *s});
                    }
                }
                if (hidden_.isEmpty()) {
                    return;
                }
                hiddenId_ = statusId;
                model_->removeStatus(statusId);
                undoTimer_.start();
                Q_EMIT canUndoChanged();
            });
}

void ForYou::undo()
{
    if (hidden_.isEmpty()) {
        return;
    }
    const QList<Hidden> rows = std::exchange(hidden_, {});
    undoTimer_.stop();
    Q_EMIT canUndoChanged();
    connect(pages_->call(social::undoLessLikeThis(std::exchange(hiddenId_, {}))), &ApiCall::finished, this,
            [this, rows](bool ok, const QVariant&, const QString& error) {
                if (!ok) {
                    Q_EMIT pages_->message(error);
                    return;
                }
                for (const Hidden& h : rows) {
                    if (model_ != nullptr && model_->indexOfStatus(h.status.id) < 0) {
                        model_->restoreStatus(h.row, h.status);
                    }
                }
            });
}

void ForYou::forgetHidden()
{
    undoTimer_.stop();
    if (!hidden_.isEmpty()) {
        hidden_.clear();
        hiddenId_.clear();
        Q_EMIT canUndoChanged();
    }
}

void ForYou::opened(const QString& statusId)
{
    record(statusId, QStringLiteral("open"), QStringLiteral("detail"));
}

void ForYou::onScreen(int first, int last, const QString& source)
{
    if (!learns() || model_ == nullptr) {
        return;
    }
    const qint64 now = clock_.elapsed();
    if (source != source_) {
        source_ = source;
        seen_.clear();
    }
    // The first rows were there before the first scroll said so.
    const qint64 since = seen_.isEmpty() ? now - kSkipBelowMs : now;
    QHash<QString, qint64> visible;
    for (int row = std::max(0, first); row <= last && row < model_->rowCount(); ++row) {
        if (const QString id = model_->statusIdAt(row); !id.isEmpty()) {
            visible.insert(id, seen_.value(id, since));
        }
    }
    for (auto it = seen_.cbegin(); it != seen_.cend(); ++it) {
        if (!visible.contains(it.key()) && now - it.value() < kSkipBelowMs) {
            record(it.key(), QStringLiteral("skip"), source);
        }
    }
    seen_ = std::move(visible);
}

void ForYou::record(const QString& statusId, const QString& kind, const QString& context)
{
    if (!learns() || statusId.isEmpty()) {
        return;
    }
    signals_.append(QJsonObject{{QStringLiteral("status_id"), statusId}, {QStringLiteral("kind"), kind},
                                {QStringLiteral("context"), context}});
    // The newest are kept when more was scrolled past than one request holds.
    while (signals_.size() > kMaxSignals) {
        signals_.removeFirst();
    }
    if (!signalTimer_.isActive()) {
        signalTimer_.start();
    }
}

void ForYou::flush()
{
    if (signals_.isEmpty()) {
        return;
    }
    // A signal is a hint: one that does not arrive is not sent again.
    connect(pages_->call(social::interestSignals(std::exchange(signals_, {}))), &ApiCall::finished, this,
            [this](bool ok, const QVariant&, const QString&) {
                if (!ok) {
                    // Refused: learning was turned off elsewhere.
                    refresh();
                }
            });
}

}  // namespace aloha::ui
