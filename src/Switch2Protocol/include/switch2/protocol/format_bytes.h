#pragma once

#include <cstddef>
#include <span>
#include <string>

namespace switch2::protocol
{

// Bytes in hexadecimal, each after a space.
[[nodiscard]] std::string FormatBytes(std::span<const std::byte> bytes);

} // namespace switch2::protocol
