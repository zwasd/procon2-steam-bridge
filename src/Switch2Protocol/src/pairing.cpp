#include "switch2/protocol/pairing.h"

#include "memory_read.h"

#include "switch2/protocol/command.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace switch2::protocol
{
namespace
{

constexpr std::size_t kAddressSize = 6;

constexpr PairingKey kControllerKey{
    std::byte{0x5C}, std::byte{0xF6}, std::byte{0xEE}, std::byte{0x79},
    std::byte{0x2C}, std::byte{0xDF}, std::byte{0x05}, std::byte{0xE1},
    std::byte{0xBA}, std::byte{0x2B}, std::byte{0x63}, std::byte{0x25},
    std::byte{0xC4}, std::byte{0x1A}, std::byte{0x5F}, std::byte{0x10},
};

constexpr std::uint32_t kPairedHostsAddress = 0x1FA000;
constexpr std::size_t kFirstHostOffset = 0x08;
constexpr std::size_t kHostSize = 0x28;
constexpr std::size_t kMaximumHosts = 2; // The controller never stores more.

template <std::size_t Size> std::array<std::byte, Size> MakePairingCommand(std::uint8_t subcommand)
{
    return {std::byte{0x15}, kCommandRequest,
            std::byte{0x01}, std::byte{subcommand},
            std::byte{},     static_cast<std::byte>(Size - kCommandHeaderSize)};
}

std::array<std::byte, 25> MakeKeyCommand(std::uint8_t subcommand, const PairingKey& key)
{
    auto command = MakePairingCommand<25>(subcommand);
    std::ranges::copy(key, std::span(command).subspan(kCommandHeaderSize + 1).begin());
    return command;
}

PairingKey Reversed(PairingKey key)
{
    std::ranges::reverse(key);
    return key;
}

} // namespace

std::array<std::byte, 22> MakeSendHostAddress(std::uint64_t hostAddress)
{
    auto command = MakePairingCommand<22>(0x01);
    command[kCommandHeaderSize + 1] =
        std::byte{2}; // Two addresses. We have one, so we send it twice.
    for (std::size_t i = 0; i < 2 * kAddressSize; ++i)
    {
        const std::size_t shift = 8 * (i % kAddressSize);
        command.at(kCommandHeaderSize + 2 + i) =
            static_cast<std::byte>((hostAddress >> shift) & 0xFFU);
    }
    return command;
}

std::array<std::byte, 25> MakeSendHostKey(const PairingKey& hostKey)
{
    return MakeKeyCommand(0x04, hostKey);
}

std::array<std::byte, 25> MakeSendChallenge(const PairingKey& challenge)
{
    return MakeKeyCommand(0x02, challenge);
}

std::array<std::byte, 9> MakeFinishPairing()
{
    return MakePairingCommand<9>(0x03);
}

bool HasAnswer(std::span<const std::byte> reply, const PairingKey& answer)
{
    // Sources disagree by a byte about where it starts, so look for it anywhere after the header.
    return reply.size() > kCommandHeaderSize &&
           !std::ranges::search(reply.subspan(kCommandHeaderSize), answer).empty();
}

bool HasControllerKey(std::span<const std::byte> reply)
{
    return HasAnswer(reply, kControllerKey);
}

ChallengeInput MakeChallengeInput(const PairingKey& hostKey, const PairingKey& challenge)
{
    PairingKey key{};
    std::ranges::transform(hostKey, kControllerKey, key.begin(),
                           [](std::byte left, std::byte right) { return left ^ right; });
    return {.key = Reversed(key), .data = Reversed(challenge)};
}

ReadCommand MakeReadPairedHosts()
{
    return MakeMemoryRead(kPairedHostsAddress);
}

std::optional<std::vector<std::uint64_t>> ParsePairedHostsReply(std::span<const std::byte> reply)
{
    const auto block = FindMemoryBlock(kPairedHostsAddress, reply);
    if (!block)
    {
        return std::nullopt;
    }
    const auto count = std::to_integer<std::size_t>(block->front());
    if (count == 0xFF) // Never written.
    {
        return std::vector<std::uint64_t>{};
    }
    if (count > kMaximumHosts)
    {
        return std::nullopt;
    }
    std::vector<std::uint64_t> hosts;
    for (std::size_t i = 0; i < count; ++i)
    {
        std::uint64_t address = 0;
        for (const std::byte value :
             block->subspan(kFirstHostOffset + (i * kHostSize), kAddressSize))
        {
            address = (address << 8U) | std::to_integer<std::uint64_t>(value);
        }
        hosts.push_back(address);
    }
    return hosts;
}

} // namespace switch2::protocol
