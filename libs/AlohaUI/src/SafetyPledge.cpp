// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/SafetyPledge.h"

#include <QSettings>

namespace aloha::ui {

namespace {
const auto kVersionKey  = QStringLiteral("onboarding/pledgeVersion");
const auto kAcceptedKey = QStringLiteral("onboarding/pledgeAcceptedAt");
}  // namespace

SafetyPledge::SafetyPledge(QObject* parent) : QObject(parent) {}

bool SafetyPledge::accepted() const
{
    return QSettings().value(kVersionKey, 0).toInt() >= kVersion;
}

QDateTime SafetyPledge::acceptedAt() const
{
    return QSettings().value(kAcceptedKey).toDateTime();
}

void SafetyPledge::accept()
{
    const bool was = accepted();
    QSettings settings;
    settings.setValue(kVersionKey, kVersion);
    settings.setValue(kAcceptedKey, QDateTime::currentDateTimeUtc());
    if (!was) {
        Q_EMIT acceptedChanged();
    }
}

}  // namespace aloha::ui
