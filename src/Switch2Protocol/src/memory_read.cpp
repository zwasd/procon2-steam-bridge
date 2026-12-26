#include "memory_read.h"

#include "byte_reader.h"

#include "switch2/protocol/command.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace switch2::protocol
{
namespace
{

// Published by github.com/ndeadly/switch2_controller_research.
constexpr std::size_t kLengthOffset = 8;
constexpr std::size_t kAddressOffset = 12;
constexpr std::size_t kDataOffset = 16;
constexpr std::size_t kBlockSize = 0x40;

} // namespace

ReadCommand MakeMemoryRead(std::uint32_t address)
{
    ReadCommand command{std::byte{0x02}, kCommandRequest, std::byte{0x01},
                        std::byte{0x01}, std::byte{0x00}, std::byte{0x08}};
    command[12] = static_cast<std::byte>(address & 0xFFU);
    command[13] = static_cast<std::byte>((address >> 8U) & 0xFFU);
    command[14] = static_cast<std::byte>((address >> 16U) & 0xFFU);
    command[15] = static_cast<std::byte>((address >> 24U) & 0xFFU);
    return command;
}

std::optional<std::span<const std::byte>> FindMemoryBlock(std::uint32_t address,
                                                          std::span<const std::byte> reply)
{
    if (reply.size() < kDataOffset + kBlockSize || reply[kLengthOffset] != std::byte{kBlockSize} ||
        ReadUint32LittleEndian(reply, kAddressOffset) != address)
    {
        return std::nullopt;
    }
    return reply.subspan(kDataOffset, kBlockSize);
}

} // namespace switch2::protocol
