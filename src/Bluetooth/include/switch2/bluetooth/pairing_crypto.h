#pragma once

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/pairing.h"

#include <expected>

namespace switch2::bluetooth
{

// Both use Windows' own cryptography.
[[nodiscard]] std::expected<protocol::PairingKey, BluetoothError> MakeRandomKey();
// AES-128 of a single block.
[[nodiscard]] std::expected<protocol::PairingKey, BluetoothError> Encrypt(
    const protocol::ChallengeInput& input);

} // namespace switch2::bluetooth
