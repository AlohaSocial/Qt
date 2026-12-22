// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/ApiError.h"

#include <QCoreApplication>

namespace aloha::network {

ApiError ApiError::transport(QString detail)
{
    ApiError e;
    e.kind = Kind::Transport;
    e.serverMessage = std::move(detail);
    return e;
}

ApiError ApiError::http(int status, QString serverMessage)
{
    ApiError e;
    e.httpStatus    = status;
    e.serverMessage = std::move(serverMessage);
    if (status == 401) {
        e.kind = Kind::Unauthorised;
    } else if (status == 429) {
        e.kind = Kind::RateLimited;
    } else {
        e.kind = Kind::Http;
    }
    return e;
}

ApiError ApiError::decode(QString detail)
{
    ApiError e;
    e.kind = Kind::Decode;
    e.serverMessage = std::move(detail);
    return e;
}

ApiError ApiError::cancelled()
{
    ApiError e;
    e.kind = Kind::Cancelled;
    return e;
}

ApiError ApiError::needsNextcloudLogin()
{
    ApiError e;
    e.kind = Kind::NeedsNextcloud;
    e.serverMessage = QCoreApplication::translate("ApiError", "Connect your Nextcloud in Settings first.");
    return e;
}

bool ApiError::isRetryable() const
{
    switch (kind) {
    case Kind::Transport:
    case Kind::RateLimited:
        return true;
    case Kind::Cancelled:
    case Kind::Unauthorised:
    case Kind::Decode:
    case Kind::NeedsNextcloud:
        return false;
    case Kind::Http:
        // 5xx may pass; 4xx will not, and hammering a server that has said
        // no is the behaviour rate limits exist to stop.
        return httpStatus >= 500;
    }
    return false;
}

bool ApiError::requiresReauthentication() const
{
    return kind == Kind::Unauthorised;
}

bool ApiError::suggestsReprobe() const
{
    return kind == Kind::Http && httpStatus == 404;
}

QString ApiError::toString() const
{
    switch (kind) {
    case Kind::Transport:
        return QStringLiteral("transport: %1").arg(serverMessage);
    case Kind::Http:
        return QStringLiteral("HTTP %1: %2").arg(httpStatus).arg(serverMessage);
    case Kind::Decode:
        return QStringLiteral("decode: %1").arg(serverMessage);
    case Kind::Cancelled:
        return QStringLiteral("cancelled");
    case Kind::RateLimited:
        return QStringLiteral("rate limited");
    case Kind::Unauthorised:
        return QStringLiteral("unauthorised");
    case Kind::NeedsNextcloud:
        return serverMessage;
    }
    return QStringLiteral("unknown");
}

}  // namespace aloha::network
