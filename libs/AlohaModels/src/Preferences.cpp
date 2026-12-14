// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/Preferences.h"

#include <algorithm>

namespace aloha::models {
namespace {

/// Only a number counts. A null, a string or a missing key is "not this
/// server's feature", never "off" — off is an explicit 0.
std::optional<int> readMinutes(const QJsonValue& v)
{
    if (!v.isDouble()) {
        return std::nullopt;
    }
    return std::max(readInt(v), 0);
}

}  // namespace

Preferences Preferences::fromJson(const QJsonObject& o)
{
    Preferences p;
    p.breakReminderMinutes = readMinutes(o[u"wellbeing:break_reminder_minutes"]);
    return p;
}

std::optional<int> readBreakReminderAnswer(const QJsonObject& o)
{
    return readMinutes(o[u"minutes"]);
}

}  // namespace aloha::models
