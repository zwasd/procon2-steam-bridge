#include "switch2/bluetooth/controller_commands.h"
#include "switch2/bluetooth/types.h"
#include "switch2/protocol/controller_data.h"

#include "switch2/bluetooth/pairing_crypto.h"
#include "switch2/protocol/pairing.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <span>
#include <string>
#include <vector>

#include <gtest/gtest.h>

namespace switch2::bluetooth
{
namespace
{

using Bytes = std::vector<std::byte>;

constexpr std::size_t kSubcommand = 3;
constexpr std::size_t kKeyStart = 9;
constexpr std::byte kSendKey{0x04};
constexpr std::byte kSendChallenge{0x02};
constexpr std::byte kFinish{0x03};

std::unexpected<BluetoothError> Failure(BluetoothErrorCode code)
{
    return std::unexpected(BluetoothError{.code = code, .detail = "test"});
}

protocol::PairingKey KeyIn(std::span<const std::byte> command)
{
    protocol::PairingKey key{};
    std::ranges::copy(command.subspan(kKeyStart, key.size()), key.begin());
    return key;
}

// Answers the pairing commands as a controller does, and remembers what it was sent.
struct FakeController
{
    bool knowsKey{true};
    bool provesKey{true};
    protocol::PairingKey hostKey{};
    std::vector<std::byte> subcommands;

    std::expected<Bytes, BluetoothError> Reply(std::span<const std::byte> command)
    {
        subcommands.push_back(command[kSubcommand]);
        Bytes reply(kKeyStart);
        if (command[kSubcommand] == kSendKey)
        {
            hostKey = KeyIn(command);
            // The controller's half, which is published and always the same.
            constexpr auto kKey =
                std::to_array<std::uint8_t>({0x5C, 0xF6, 0xEE, 0x79, 0x2C, 0xDF, 0x05, 0xE1, 0xBA,
                                             0x2B, 0x63, 0x25, 0xC4, 0x1A, 0x5F, 0x10});
            std::ranges::transform(kKey, std::back_inserter(reply), [this](std::uint8_t value) {
                return knowsKey ? std::byte{value} : std::byte{};
            });
        }
        if (command[kSubcommand] == kSendChallenge && provesKey)
        {
            const auto answer = Encrypt(protocol::MakeChallengeInput(hostKey, KeyIn(command)));
            if (!answer)
            {
                return std::unexpected(answer.error());
            }
            reply.insert(reply.end(), answer->begin(), answer->end());
        }
        return reply;
    }

    ControllerCommands Commands()
    {
        return ControllerCommands(
            [this](std::span<const std::byte> command) { return Reply(command); });
    }

    [[nodiscard]] bool WasFinished() const
    {
        return std::ranges::contains(subcommands, kFinish);
    }
};

TEST(ControllerCommandsTest, PairsWithAControllerThatProvesTheKey)
{
    FakeController controller;
    EXPECT_TRUE(controller.Commands().PairWith(0x010203040506ULL).has_value());
    EXPECT_EQ(controller.subcommands, (Bytes{std::byte{0x01}, kSendKey, kSendChallenge, kFinish}));
}

TEST(ControllerCommandsTest, NeverStoresAPairingAfterAWrongAnswer)
{
    FakeController stranger{.knowsKey = false};
    EXPECT_FALSE(stranger.Commands().PairWith(1).has_value());
    EXPECT_FALSE(stranger.WasFinished());

    FakeController unproven{.provesKey = false};
    EXPECT_FALSE(unproven.Commands().PairWith(1).has_value());
    EXPECT_FALSE(unproven.WasFinished());
}

std::string DetailWhenFinishFails(BluetoothErrorCode code)
{
    FakeController controller;
    const ControllerCommands commands([&](std::span<const std::byte> command) {
        return command[kSubcommand] == kFinish ? std::expected<Bytes, BluetoothError>(Failure(code))
                                               : controller.Reply(command);
    });
    const auto paired = commands.PairWith(1);
    EXPECT_FALSE(paired.has_value());
    return paired ? std::string{} : paired.error().detail;
}

TEST(ControllerCommandsTest, SaysWhenThePairingMayHaveBeenStored)
{
    EXPECT_TRUE(DetailWhenFinishFails(BluetoothErrorCode::Timeout).contains("may or may not"));
    EXPECT_EQ(DetailWhenFinishFails(BluetoothErrorCode::CommandRejected), "test");
}

// Answers reads of the paired hosts. The last byte of each address is its position.
std::vector<std::uint64_t> HostsWhenThereAre(std::uint8_t count, int expectedReads)
{
    int reads = 0;
    const ControllerCommands commands([&](std::span<const std::byte> command) {
        ++reads;
        Bytes reply(command.begin(), command.end());
        reply.resize(command.size() + std::to_integer<std::size_t>(command[8]));
        reply.at(command.size()) = reads == 1 ? std::byte{count} : std::byte{};
        reply.back() = static_cast<std::byte>(reads);
        return std::expected<Bytes, BluetoothError>(reply);
    });
    const auto hosts = commands.ReadPairedHosts();
    EXPECT_TRUE(hosts.has_value());
    EXPECT_EQ(reads, expectedReads);
    return hosts.value_or(std::vector<std::uint64_t>{});
}

TEST(ControllerCommandsTest, ReadsOnlyTheHostsThatExist)
{
    EXPECT_EQ(HostsWhenThereAre(0, 1), (std::vector<std::uint64_t>{}));
    EXPECT_EQ(HostsWhenThereAre(1, 1), (std::vector<std::uint64_t>{1}));
    EXPECT_EQ(HostsWhenThereAre(2, 2), (std::vector<std::uint64_t>{1, 2}));
}

TEST(ControllerCommandsTest, EnablesMotionOnlyIfTheFirstCommandIsAccepted)
{
    int sent = 0;
    const ControllerCommands commands([&sent](std::span<const std::byte> /*command*/) {
        ++sent;
        return std::expected<Bytes, BluetoothError>(Failure(BluetoothErrorCode::CommandRejected));
    });
    EXPECT_FALSE(commands.EnableMotion().has_value());
    EXPECT_EQ(sent, 1);
}

int ReadsBeforeGivingUp(BluetoothErrorCode code)
{
    int sent = 0;
    const ControllerCommands commands([&sent, code](std::span<const std::byte> /*command*/) {
        ++sent;
        return std::expected<Bytes, BluetoothError>(Failure(code));
    });
    EXPECT_FALSE(commands.ReadControllerData().has_value());
    return sent;
}

TEST(ControllerCommandsTest, StopsReadingDataOnceTheControllerIsGone)
{
    EXPECT_EQ(ReadsBeforeGivingUp(BluetoothErrorCode::DeviceUnreachable), 1);
    // A refusal concerns only one block. The missing calibration is reported at the end.
    EXPECT_EQ(ReadsBeforeGivingUp(BluetoothErrorCode::CommandRejected),
              static_cast<int>(protocol::kHostMemoryAddresses.size()));
}

} // namespace
} // namespace switch2::bluetooth
