#include "switch2/protocol/controller_data.h"

#include "memory_read.h"

#include "switch2/protocol/command.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace switch2::protocol
{
namespace
{

constexpr std::size_t kMaximumFirmwareSize = 32; // Published replies hold 12 bytes.

} // namespace

std::optional<MemoryBlock> ControllerData::BlockAt(std::uint32_t address) const
{
    for (std::size_t i = 0; i < kHostMemoryAddresses.size(); ++i)
    {
        if (kHostMemoryAddresses.at(i) == address)
        {
            return memory.at(i);
        }
    }
    return std::nullopt;
}

ReadCommand MakeReadHostMemory(std::size_t index)
{
    return MakeMemoryRead(kHostMemoryAddresses.at(index));
}

std::optional<MemoryBlock> ParseHostMemoryReply(std::size_t index, std::span<const std::byte> reply)
{
    const auto found = FindMemoryBlock(kHostMemoryAddresses.at(index), reply);
    if (!found)
    {
        return std::nullopt;
    }
    MemoryBlock block{};
    std::ranges::copy(*found, block.begin());
    return block;
}

// Published by github.com/ndeadly/switch2_controller_research.
ShortCommand MakeReadFirmware()
{
    return {std::byte{0x10}, kCommandRequest, std::byte{0x01}, std::byte{0x01}};
}

std::optional<std::vector<std::byte>> ParseFirmwareReply(std::span<const std::byte> reply)
{
    if (reply.size() <= kCommandHeaderSize ||
        reply.size() > kCommandHeaderSize + kMaximumFirmwareSize)
    {
        return std::nullopt;
    }
    const auto data = reply.subspan(kCommandHeaderSize);
    return std::vector(data.begin(), data.end());
}

std::optional<std::string> FormatFirmwareVersion(std::span<const std::byte> firmware)
{
    if (firmware.size() < 3)
    {
        return std::nullopt;
    }
    return std::format("{}.{}.{}", std::to_integer<unsigned>(firmware[0]),
                       std::to_integer<unsigned>(firmware[1]),
                       std::to_integer<unsigned>(firmware[2]));
}

} // namespace switch2::protocol
