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
constexpr std::uint8_t kBlockSize = 0x40;

constexpr std::byte kReadBlock{0x01};
constexpr std::byte kReadBytes{0x04};

ReadCommand MakeRead(std::byte subcommand, std::uint32_t address)
{
    ReadCommand command{std::byte{0x02}, kCommandRequest, std::byte{0x01},
                        subcommand,      std::byte{0x00}, std::byte{0x08}};
    command[12] = static_cast<std::byte>(address & 0xFFU);
    command[13] = static_cast<std::byte>((address >> 8U) & 0xFFU);
    command[14] = static_cast<std::byte>((address >> 16U) & 0xFFU);
    command[15] = static_cast<std::byte>((address >> 24U) & 0xFFU);
    return command;
}

} // namespace

ReadCommand MakeMemoryRead(std::uint32_t address)
{
    return MakeRead(kReadBlock, address);
}

ReadCommand MakeShortMemoryRead(std::uint32_t address, std::uint8_t size)
{
    auto command = MakeRead(kReadBytes, address);
    command[kLengthOffset] = std::byte{size};
    command[kLengthOffset + 1] = std::byte{0x7E}; // Always this. Its meaning is not known.
    return command;
}

std::optional<std::span<const std::byte>> FindMemoryBlock(std::uint32_t address,
                                                          std::span<const std::byte> reply)
{
    return FindMemory(address, kBlockSize, reply);
}

std::optional<std::span<const std::byte>> FindMemory(std::uint32_t address, std::uint8_t size,
                                                     std::span<const std::byte> reply)
{
    if (reply.size() < kDataOffset + size || reply[kLengthOffset] != std::byte{size} ||
        ReadUint32LittleEndian(reply, kAddressOffset) != address)
    {
        return std::nullopt;
    }
    return reply.subspan(kDataOffset, size);
}

} // namespace switch2::protocol
