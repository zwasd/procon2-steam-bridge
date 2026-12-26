#pragma once

#include "switch2/protocol/command.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace switch2::protocol
{

// Private to this library, so that callers can read only the places it offers.
[[nodiscard]] ReadCommand MakeMemoryRead(std::uint32_t address);
// Reads only `size` bytes, for places next to a secret. The controller allows at most 0x4F.
[[nodiscard]] ReadCommand MakeShortMemoryRead(std::uint32_t address, std::uint8_t size);

// The 64 bytes that were read, or nothing if the reply is malformed or for another address.
[[nodiscard]] std::optional<std::span<const std::byte>> FindMemoryBlock(
    std::uint32_t address, std::span<const std::byte> reply);
// The same for a short read of `size` bytes.
[[nodiscard]] std::optional<std::span<const std::byte>> FindMemory(
    std::uint32_t address, std::uint8_t size, std::span<const std::byte> reply);

} // namespace switch2::protocol
