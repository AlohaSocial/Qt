// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/SignatureVerifier.h"

namespace aloha::platform {

const SignatureVerifier* SignatureVerifier::system()
{
    return nullptr;
}

}  // namespace aloha::platform
