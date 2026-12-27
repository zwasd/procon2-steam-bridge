#include "switch2/protocol/command.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

namespace switch2::protocol
{
namespace
{

// Published by github.com/ndeadly/switch2_controller_research.
constexpr std::size_t kCommandOffset = 0;
constexpr std::size_t kDirectionOffset = 1;
constexpr std::size_t kSubcommandOffset = 3;
constexpr std::size_t kAcknowledgementOffset = 5;

constexpr std::size_t kReadAddressOffset = 12;
constexpr std::size_t kReadAddressSize = 4;
constexpr std::size_t kReadSize = kReadAddressOffset + kReadAddressSize;

constexpr std::byte kMemory{0x02};
constexpr std::byte kFeatureSelect{0x0C};
constexpr std::byte kSetMask{0x02};
constexpr std::byte kEnable{0x04};
constexpr std::byte kReply{0x01};
constexpr std::byte kBluetooth{0x01};
constexpr std::byte kAccepted{0x78}; // Seen in every published Bluetooth reply.

FeatureCommand MakeFeatureCommand(std::byte subcommand, std::uint8_t features)
{
    constexpr std::byte kZero{};
    constexpr std::byte kDataLength{4};
    return {kFeatureSelect, kCommandRequest, kBluetooth,          subcommand, kZero, kDataLength,
            kZero,          kZero,           std::byte{features}, kZero,      kZero, kZero};
}

} // namespace

FeatureCommand MakeSetFeatureMask(std::uint8_t features)
{
    return MakeFeatureCommand(kSetMask, features);
}

FeatureCommand MakeEnableFeatures(std::uint8_t features)
{
    return MakeFeatureCommand(kEnable, features);
}

LightCommand MakeSetPlayerLights(std::uint8_t lights)
{
    constexpr std::byte kPlayerLights{0x09};
    constexpr std::byte kSetLights{0x07};
    LightCommand command{kPlayerLights, kCommandRequest, kBluetooth,
                         kSetLights,    std::byte{},     std::byte{8}};
    command[kCommandHeaderSize] = static_cast<std::byte>(lights & 0x0FU);
    return command;
}

std::expected<void, ReplyError> CheckReply(std::span<const std::byte> command,
                                           std::span<const std::byte> reply)
{
    if (command.size() < kCommandHeaderSize || reply.size() < kCommandHeaderSize ||
        reply[kCommandOffset] != command[kCommandOffset] ||
        reply[kSubcommandOffset] != command[kSubcommandOffset] || reply[kDirectionOffset] != kReply)
    {
        return std::unexpected(ReplyError::Unrelated);
    }
    // Every memory read has the same command numbers, so a late reply differs only in its address.
    if (command[kCommandOffset] == kMemory && command.size() == kReadSize &&
        reply.size() >= kReadSize &&
        !std::ranges::equal(command.subspan(kReadAddressOffset),
                            reply.subspan(kReadAddressOffset, kReadAddressSize)))
    {
        return std::unexpected(ReplyError::Unrelated);
    }
    if (reply[kAcknowledgementOffset] != kAccepted)
    {
        return std::unexpected(ReplyError::Rejected);
    }
    return {};
}

} // namespace switch2::protocol
