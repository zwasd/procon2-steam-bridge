#pragma once

#include "switch2/protocol/command.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace switch2::protocol
{

// Nintendo's own pairing. It stores a host's address and a key in the controller, which then looks
// for that host when a button is pressed. The controller keeps one host, so this replaces a
// console.
//
// Published by github.com/ndeadly/switch2_controller_research. The framing follows Pad2Link
// (MIT licence, github.com/Akkeoss/Pad2Link), which has paired real controllers with it.

using PairingKey = std::array<std::byte, 16>;

// The addresses are 48-bit numbers, as Windows gives them.
[[nodiscard]] std::array<std::byte, 22> MakeSendHostAddress(std::uint64_t hostAddress);
// Our half of the key. The controller's half is always the same.
[[nodiscard]] std::array<std::byte, 25> MakeSendHostKey(const PairingKey& hostKey);
// The controller proves that it has the whole key by encrypting `challenge` with it.
[[nodiscard]] std::array<std::byte, 25> MakeSendChallenge(const PairingKey& challenge);
// Makes the controller store the pairing. Nothing is stored before this.
[[nodiscard]] std::array<std::byte, 9> MakeFinishPairing();

[[nodiscard]] bool HasControllerKey(std::span<const std::byte> reply);
[[nodiscard]] bool HasAnswer(std::span<const std::byte> reply, const PairingKey& answer);

// The answer to expect is AES-128 of `data` with `key`.
struct ChallengeInput
{
    PairingKey key{};
    PairingKey data{};
};
[[nodiscard]] ChallengeInput MakeChallengeInput(const PairingKey& hostKey,
                                                const PairingKey& challenge);

// Reads which hosts the controller knows. The reply also holds a secret key: never log it.
[[nodiscard]] ReadCommand MakeReadPairedHosts();
// Empty if it knows none. Nothing if the reply is malformed. A console stores two addresses.
[[nodiscard]] std::optional<std::vector<std::uint64_t>> ParsePairedHostsReply(
    std::span<const std::byte> reply);

} // namespace switch2::protocol
