#include "switch2/protocol/format_bytes.h"

#include <cstddef>
#include <format>
#include <iterator>
#include <span>
#include <string>

namespace switch2::protocol
{

std::string FormatBytes(std::span<const std::byte> bytes)
{
    std::string text;
    for (const std::byte value : bytes)
    {
        std::format_to(std::back_inserter(text), " {:02x}", std::to_integer<unsigned>(value));
    }
    return text;
}

} // namespace switch2::protocol
