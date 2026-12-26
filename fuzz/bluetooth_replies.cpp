#include "require.h"
#include "targets.h"

#include "switch2/protocol/command.h"
#include "switch2/protocol/controller_data.h"
#include "switch2/protocol/motion_calibration.h"
#include "switch2/protocol/pairing.h"
#include "switch2/protocol/stick_calibration.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace switch2::fuzz
{
namespace
{

void CheckAnswer(std::span<const std::byte> command, std::span<const std::byte> reply)
{
    if (protocol::CheckReply(command, reply))
    {
        Require(reply.size() >= protocol::kCommandHeaderSize,
                "a reply without a header was accepted");
        Require(reply.front() == command.front(), "a reply to another command was accepted");
    }
}

void CheckCalibration(std::span<const std::byte> reply)
{
    for (const auto stick : {protocol::Stick::Left, protocol::Stick::Right})
    {
        if (const auto found = protocol::ParseStickCalibrationReply(stick, reply); found)
        {
            for (const auto& axis : {found->x, found->y})
            {
                // Positions are divided by these.
                Require(axis.rangeAbove > 0 && axis.rangeBelow > 0, "stick range is zero");
            }
        }
    }
    if (const auto offset = protocol::ParseRotationOffsetReply(reply); offset)
    {
        Require(std::ranges::all_of(*offset, [](double value) { return std::abs(value) < 1.0; }),
                "rotation offset is too large");
    }
}

void CheckControllerData(std::span<const std::byte> reply)
{
    for (std::size_t i = 0; i < protocol::kHostMemoryAddresses.size(); ++i)
    {
        static_cast<void>(protocol::ParseHostMemoryReply(i, reply));
        CheckAnswer(protocol::MakeReadHostMemory(i), reply);
    }
    if (const auto firmware = protocol::ParseFirmwareReply(reply); firmware)
    {
        Require(!firmware->empty() && firmware->size() < reply.size(), "firmware is too long");
        static_cast<void>(protocol::FormatFirmwareVersion(*firmware));
    }
}

void CheckPairing(std::span<const std::byte> reply)
{
    if (const auto first = protocol::ParseFirstHostReply(reply); first)
    {
        Require(first->count <= 2, "too many hosts");
        Require(first->address >> 48U == 0, "host address is too long");
    }
    if (const auto second = protocol::ParseSecondHostReply(reply); second)
    {
        Require(*second >> 48U == 0, "host address is too long");
    }
    CheckAnswer(protocol::MakeReadFirstHost(), reply);
    static_cast<void>(protocol::HasControllerKey(reply));
    CheckAnswer(protocol::MakeFinishPairing(), reply);
}

} // namespace

void BluetoothReplies(std::span<const std::byte> data)
{
    CheckCalibration(data);
    CheckControllerData(data);
    CheckPairing(data);
    // The other half as the command, so that commands of any length are tried too.
    const std::size_t half = data.size() / 2;
    CheckAnswer(data.first(half), data.subspan(half));
}

} // namespace switch2::fuzz
