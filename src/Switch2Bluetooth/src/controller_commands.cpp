#include "controller_commands.h"

#include "switch2/bluetooth/pairing_crypto.h"
#include "switch2/protocol/command.h"
#include "switch2/protocol/memory_map.h"
#include "switch2/protocol/pairing.h"

#include <format>
#include <string_view>
#include <utility>

namespace switch2::bluetooth
{

std::expected<void, BluetoothError> EnableMotion(const CommandChannel& channel)
{
    constexpr std::uint8_t kFeatures =
        protocol::kButtonFeature | protocol::kStickFeature | protocol::kMotionFeature;
    if (const auto masked = channel.Send(protocol::MakeSetFeatureMask(kFeatures)); !masked)
    {
        return std::unexpected(masked.error());
    }
    return channel.Send(protocol::MakeEnableFeatures(kFeatures))
        .transform([](const auto& /*reply*/) {});
}

namespace
{

std::expected<protocol::StickCalibration, BluetoothError> ReadStick(const CommandChannel& channel,
                                                                    protocol::Stick stick)
{
    const auto reply = channel.Send(protocol::MakeReadStickCalibration(stick));
    if (!reply)
    {
        return std::unexpected(reply.error());
    }
    const auto calibration = protocol::ParseStickCalibrationReply(stick, *reply);
    if (!calibration)
    {
        return std::unexpected(
            BluetoothError{.code = BluetoothErrorCode::ProtocolError,
                           .detail = "unusable stick calibration" + FormatBytes(*reply)});
    }
    return *calibration;
}

} // namespace

std::expected<StickCalibrations, BluetoothError> ReadStickCalibration(const CommandChannel& channel)
{
    const auto left = ReadStick(channel, protocol::Stick::Left);
    if (!left)
    {
        return std::unexpected(left.error());
    }
    const auto right = ReadStick(channel, protocol::Stick::Right);
    if (!right)
    {
        return std::unexpected(right.error());
    }
    return StickCalibrations{.left = *left, .right = *right};
}

std::expected<protocol::RotationOffset, BluetoothError> ReadRotationOffset(
    const CommandChannel& channel)
{
    const auto reply = channel.Send(protocol::MakeReadRotationOffset());
    if (!reply)
    {
        return std::unexpected(reply.error());
    }
    const auto offset = protocol::ParseRotationOffsetReply(*reply);
    if (!offset)
    {
        return std::unexpected(
            BluetoothError{.code = BluetoothErrorCode::ProtocolError,
                           .detail = "unusable motion calibration" + FormatBytes(*reply)});
    }
    return *offset;
}

std::expected<protocol::ControllerData, BluetoothError> ReadControllerData(
    const CommandChannel& channel, const LinkMonitor& link)
{
    protocol::ControllerData data;
    for (std::size_t i = 0; i < protocol::kHostMemoryAddresses.size(); ++i)
    {
        const auto reply = channel.Send(protocol::MakeReadHostMemory(i));
        if (reply)
        {
            data.memory.at(i) = protocol::ParseHostMemoryReply(i, *reply);
        }
        else if (const auto code = reply.error().code;
                 link.WasDropped() || (code != BluetoothErrorCode::CommandRejected &&
                                       code != BluetoothErrorCode::Timeout))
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
    if (const auto reply = channel.Send(protocol::MakeReadFirmware()); reply)
    {
        data.firmware = protocol::ParseFirmwareReply(*reply).value_or(std::vector<std::byte>{});
    }
    return data;
}

std::expected<std::vector<std::uint64_t>, BluetoothError> ReadPairedHosts(
    const CommandChannel& channel)
{
    const auto reply = channel.Send(protocol::MakeReadPairedHosts());
    if (!reply)
    {
        return std::unexpected(reply.error());
    }
    auto hosts = protocol::ParsePairedHostsReply(*reply);
    if (!hosts)
    {
        // The reply is not shown, because it holds a secret key.
        return std::unexpected(BluetoothError{.code = BluetoothErrorCode::ProtocolError,
                                              .detail = "the pairing data has an unknown form"});
    }
    return std::move(*hosts);
}

std::expected<void, BluetoothError> PairWith(const CommandChannel& channel,
                                             std::uint64_t hostAddress)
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

    if (const auto sent = channel.Send(protocol::MakeSendHostAddress(hostAddress)); !sent)
    {
        return std::unexpected(sent.error());
    }
    const auto keyReply = channel.Send(protocol::MakeSendHostKey(*hostKey));
    if (!keyReply)
    {
        return std::unexpected(keyReply.error());
    }
    if (!protocol::HasControllerKey(*keyReply))
    {
        return wrongAnswer("the controller gave an unknown key");
    }
    const auto answer = channel.Send(protocol::MakeSendChallenge(*challenge));
    if (!answer)
    {
        return std::unexpected(answer.error());
    }
    if (!protocol::HasAnswer(*answer, *expected))
    {
        return wrongAnswer("the controller did not confirm the key");
    }
    return channel.Send(protocol::MakeFinishPairing()).transform([](const auto& /*reply*/) {});
}

std::expected<void, BluetoothError> SetPlayerLights(const CommandChannel& channel,
                                                    std::uint8_t lights)
{
    return channel.Send(protocol::MakeSetPlayerLights(lights)).transform([](const auto& /*reply*/) {
    });
}

} // namespace switch2::bluetooth
