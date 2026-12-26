#include "switch2/protocol/pairing.h"

#include "memory_read.h"

#include "switch2/protocol/command.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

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

// The count, then the first host at 0x08 and the second at 0x30. A secret key follows each host, at
// 0x1A and 0x42, so these reads stop before it.
constexpr std::uint32_t kPairedHostsAddress = 0x1FA000;
constexpr std::size_t kFirstHostOffset = 0x08;
constexpr std::uint8_t kFirstReadSize = kFirstHostOffset + kAddressSize;
constexpr std::uint32_t kSecondHostAddress = kPairedHostsAddress + 0x30;
constexpr std::size_t kMaximumHosts = 2; // The controller never stores more.

std::uint64_t ReadAddress(std::span<const std::byte> bytes)
{
    std::uint64_t address = 0;
    for (const std::byte value : bytes)
    {
        address = (address << 8U) | std::to_integer<std::uint64_t>(value);
    }
    return address;
}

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

ReadCommand MakeReadFirstHost()
{
    return MakeShortMemoryRead(kPairedHostsAddress, kFirstReadSize);
}

ReadCommand MakeReadSecondHost()
{
    return MakeShortMemoryRead(kSecondHostAddress, kAddressSize);
}

std::optional<FirstHost> ParseFirstHostReply(std::span<const std::byte> reply)
{
    const auto data = FindMemory(kPairedHostsAddress, kFirstReadSize, reply);
    if (!data)
    {
        return std::nullopt;
    }
    const auto count = std::to_integer<std::size_t>(data->front());
    if (count == 0 || count == 0xFF) // 0xFF: never written.
    {
        return FirstHost{};
    }
    if (count > kMaximumHosts)
    {
        return std::nullopt;
    }
    return FirstHost{.count = count, .address = ReadAddress(data->subspan(kFirstHostOffset))};
}

std::optional<std::uint64_t> ParseSecondHostReply(std::span<const std::byte> reply)
{
    return FindMemory(kSecondHostAddress, kAddressSize, reply).transform(ReadAddress);
}

} // namespace switch2::protocol
