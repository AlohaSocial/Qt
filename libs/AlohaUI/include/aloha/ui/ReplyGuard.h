// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "aloha/network/ApiError.h"

#include <utility>

namespace aloha::ui {

/// Wraps the handler of a reply so that it only runs while `generation`, a
/// member of the object the reply is delivered to, has not moved on: another
/// account is showing, or the list was cleared. What comes late belongs to
/// nobody.
template <typename Handler>
[[nodiscard]] auto whileCurrent(const int& generation, Handler handler)
{
    return [&generation, asked = generation, handler = std::move(handler)]<typename T>(
               const network::Result<T>& reply) mutable {
        if (asked == generation) {
            handler(reply);
        }
    };
}

}  // namespace aloha::ui
