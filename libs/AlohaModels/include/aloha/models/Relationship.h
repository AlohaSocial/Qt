// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "aloha/models/Account.h"

namespace aloha::models {

struct Relationship {
    QString id;
    bool following        = false;
    bool followedBy       = false;
    bool requested        = false;
    bool requestedBy      = false;
    bool blocking         = false;
    bool blockedBy        = false;
    bool muting           = false;
    bool mutingeNotifications = false;
    bool domainBlocking   = false;
    bool endorsed         = false;
    /// 05 §6 — Nextcloud Social honours `reblogs` on follow and enforces it in
    /// the timeline query, not by filtering a page.
    bool showingReblogs   = true;
    bool notifying        = false;
    QString note;

    static Decoded<Relationship> fromJson(const QJsonObject&);
    [[nodiscard]] QJsonObject toJson() const;
};

struct Status;

/// /api/v1/statuses/{id}/context
struct StatusContext {
    QList<Status> ancestors;
    QList<Status> descendants;
};

}  // namespace aloha::models
