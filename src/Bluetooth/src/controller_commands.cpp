#include "switch2/bluetooth/controller_commands.h"

#include "switch2/bluetooth/pairing_crypto.h"
#include "switch2/bluetooth/types.h"
#include "switch2/protocol/command.h"
#include "switch2/protocol/controller_data.h"
#include "switch2/protocol/format_bytes.h"
#include "switch2/protocol/headset_audio.h"
#include "switch2/protocol/memory_map.h"
#include "switch2/protocol/motion_calibration.h"
#include "switch2/protocol/pairing.h"
#include "switch2/protocol/stick_calibration.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace switch2::bluetooth
{

std::expected<void, BluetoothError> ControllerCommands::EnableMotion() const
{
    constexpr std::uint8_t kFeatures =
        protocol::kButtonFeature | protocol::kStickFeature | protocol::kMotionFeature;
    if (const auto masked = send_(protocol::MakeSetFeatureMask(kFeatures)); !masked)
    {
        return std::unexpected(masked.error());
    }
    return send_(protocol::MakeEnableFeatures(kFeatures)).transform([](const auto& /*reply*/) {});
}

namespace
{

std::expected<protocol::StickCalibration, BluetoothError> ReadStick(const CommandSender& send,
                                                                    protocol::Stick stick)
{
    const auto reply = send(protocol::MakeReadStickCalibration(stick));
    if (!reply)
    {
        return std::unexpected(reply.error());
    }
    const auto calibration = protocol::ParseStickCalibrationReply(stick, *reply);
    if (!calibration)
    {
        return std::unexpected(
            BluetoothError{.code = BluetoothErrorCode::ProtocolError,
                           .detail = "unusable stick calibration" + protocol::FormatBytes(*reply)});
    }
    return *calibration;
}

} // namespace

std::expected<StickCalibrations, BluetoothError> ControllerCommands::ReadStickCalibration() const
{
    const auto left = ReadStick(send_, protocol::Stick::Left);
    if (!left)
    {
        return std::unexpected(left.error());
    }
    const auto right = ReadStick(send_, protocol::Stick::Right);
    if (!right)
    {
        return std::unexpected(right.error());
    }
    return StickCalibrations{.left = *left, .right = *right};
}

std::expected<protocol::RotationOffset, BluetoothError> ControllerCommands::ReadRotationOffset()
    const
{
    const auto reply = send_(protocol::MakeReadRotationOffset());
    if (!reply)
    {
        return std::unexpected(reply.error());
    }
    const auto offset = protocol::ParseRotationOffsetReply(*reply);
    if (!offset)
    {
        return std::unexpected(BluetoothError{.code = BluetoothErrorCode::ProtocolError,
                                              .detail = "unusable motion calibration" +
                                                        protocol::FormatBytes(*reply)});
    }
    return *offset;
}

std::expected<protocol::ControllerData, BluetoothError> ControllerCommands::ReadControllerData()
    const
{
    protocol::ControllerData data;
    for (std::size_t i = 0; i < protocol::kHostMemoryAddresses.size(); ++i)
    {
        const auto reply = send_(protocol::MakeReadHostMemory(i));
        if (reply)
        {
            data.memory.at(i) = protocol::ParseHostMemoryReply(i, *reply);
        }
        else if (const auto code = reply.error().code;
                 code != BluetoothErrorCode::CommandRejected && code != BluetoothErrorCode::Timeout)
        {
            return std::unexpected(reply.error());
        }
    }
    for (const std::uint32_t address :
         {protocol::kLeftStickCalibrationAddress, protocol::kRightStickCalibrationAddress})
    {
        const auto block = data.BlockAt(address);
        if (!block || !protocol::ParseStickCalibration(*block))
        {
            return std::unexpected(BluetoothError{.code = BluetoothErrorCode::ProtocolError,
                                                  .detail = "unusable stick calibration"});
        }
    }
    if (const auto reply = send_(protocol::MakeReadFirmware()); reply)
    {
        data.firmware = protocol::ParseFirmwareReply(*reply).value_or(std::vector<std::byte>{});
    }
    return data;
}

std::expected<std::string, BluetoothError> ControllerCommands::ReadFirmwareVersion() const
{
    const auto reply = send_(protocol::MakeReadFirmware());
    if (!reply)
    {
        return std::unexpected(reply.error());
    }
    const auto version = protocol::ParseFirmwareReply(*reply).and_then(
        [](const auto& firmware) { return protocol::FormatFirmwareVersion(firmware); });
    if (!version)
    {
        return std::unexpected(BluetoothError{.code = BluetoothErrorCode::ProtocolError,
                                              .detail = "the firmware version is too short"});
    }
    return *version;
}

std::expected<std::vector<std::uint64_t>, BluetoothError> ControllerCommands::ReadPairedHosts()
    const
{
    // Replies are not shown, in case the controller sends more than we asked for.
    const auto unknownForm = [] {
        return std::unexpected(BluetoothError{.code = BluetoothErrorCode::ProtocolError,
                                              .detail = "the pairing data has an unknown form"});
    };
    const auto firstReply = send_(protocol::MakeReadFirstHost());
    if (!firstReply)
    {
        return std::unexpected(firstReply.error());
    }
    const auto first = protocol::ParseFirstHostReply(*firstReply);
    if (!first)
    {
        return unknownForm();
    }
    std::vector<std::uint64_t> hosts;
    if (first->count > 0)
    {
        hosts.push_back(first->address);
    }
    if (first->count > 1)
    {
        const auto secondReply = send_(protocol::MakeReadSecondHost());
        if (!secondReply)
        {
            return std::unexpected(secondReply.error());
        }
        const auto second = protocol::ParseSecondHostReply(*secondReply);
        if (!second)
        {
            return unknownForm();
        }
        hosts.push_back(*second);
    }
    return hosts;
}

std::expected<void, BluetoothError> ControllerCommands::PairWith(std::uint64_t hostAddress) const
{
    const auto wrongAnswer = [](std::string_view what) {
        return std::unexpected(
            BluetoothError{.code = BluetoothErrorCode::ProtocolError,
                           .detail = std::format("{}; nothing was stored", what)});
    };
    const auto hostKey = MakeRandomKey();
    if (!hostKey)
    {
        return std::unexpected(hostKey.error());
    }
    const auto challenge = MakeRandomKey();
    if (!challenge)
    {
        return std::unexpected(challenge.error());
    }
    const auto expected = Encrypt(protocol::MakeChallengeInput(*hostKey, *challenge));
    if (!expected)
    {
        return std::unexpected(expected.error());
    }

    if (const auto sent = send_(protocol::MakeSendHostAddress(hostAddress)); !sent)
    {
        return std::unexpected(sent.error());
    }
    const auto keyReply = send_(protocol::MakeSendHostKey(*hostKey));
    if (!keyReply)
    {
        return std::unexpected(keyReply.error());
    }
    if (!protocol::HasControllerKey(*keyReply))
    {
        return wrongAnswer("the controller gave an unknown key");
    }
    const auto answer = send_(protocol::MakeSendChallenge(*challenge));
    if (!answer)
    {
        return std::unexpected(answer.error());
    }
    if (!protocol::HasAnswer(*answer, *expected))
    {
        return wrongAnswer("the controller did not confirm the key");
    }
    return send_(protocol::MakeFinishPairing())
        .transform([](const auto& /*reply*/) {})
        .transform_error([](BluetoothError error) {
            // Without a reply, the controller may still have received the command.
            if (error.code != BluetoothErrorCode::CommandRejected)
            {
                error.detail += "; the pairing may or may not have been stored";
            }
            return error;
        });
}

std::expected<void, BluetoothError> ControllerCommands::SetPlayerLights(std::uint8_t lights) const
{
    return send_(protocol::MakeSetPlayerLights(lights)).transform([](const auto& /*reply*/) {});
}

std::expected<void, BluetoothError> ControllerCommands::StartSound() const
{
    // The console's order.
    if (const auto on = send_(protocol::MakeSetHeadsetOutput(true)); !on)
    {
        return std::unexpected(on.error());
    }
    if (const auto mode = send_(protocol::MakeSetStableHeadsetMode()); !mode)
    {
        return std::unexpected(mode.error());
    }
    return send_(protocol::MakeSetHeadsetFormat()).transform([](const auto& /*reply*/) {});
}

std::expected<void, BluetoothError> ControllerCommands::StopSound() const
{
    return send_(protocol::MakeSetHeadsetOutput(false)).transform([](const auto& /*reply*/) {});
}

} // namespace switch2::bluetooth
