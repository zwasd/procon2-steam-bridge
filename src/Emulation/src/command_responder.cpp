#include "switch2/emulation/command_responder.h"

#include "byte_writer.h"

#include "switch2/emulation/descriptors.h"
#include "switch2/emulation/stick_scaling.h"
#include "switch2/protocol/command.h"
#include "switch2/protocol/controller_data.h"
#include "switch2/protocol/input_report.h"
#include "switch2/protocol/memory_map.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace switch2::emulation
{
namespace
{

using protocol::InputReportKind;

// Commands and replies are published by github.com/ndeadly/switch2_controller_research.

constexpr unsigned Key(unsigned command, unsigned subcommand)
{
    return (command << 8U) | subcommand;
}

unsigned At(std::span<const std::byte> bytes, std::size_t offset)
{
    return std::to_integer<unsigned>(bytes[offset]);
}

// Matches the order in which SDL reads it.
Bytes StickCalibrationBlock()
{
    Bytes block(0x28);
    for (const unsigned value : {kStickCentre, kStickRange, kStickRange})
    {
        // The same value for X and Y, 12 bits each.
        AppendByte(block, value);
        AppendByte(block, (value >> 8U) | (value << 4U));
        AppendByte(block, value >> 4U);
    }
    return block;
}

Bytes MadeUpBlock(std::uint32_t address, unsigned number)
{
    Bytes block;
    switch (address)
    {
    case protocol::kIdentityAddress:
        AppendLittle16(block, 1);
        AppendPadded(block, std::format("S2WVIRTUAL{:04}", number), 16);
        AppendLittle16(block, kVendorId);
        AppendLittle16(block, kProductId);
        break;
    case protocol::kRotationCalibrationAddress:     // No bias.
    case protocol::kAccelerationCalibrationAddress: // No bias.
        block.resize(protocol::kMemoryBlockSize);
        break;
    case protocol::kLeftStickCalibrationAddress:
    case protocol::kRightStickCalibrationAddress:
        block = StickCalibrationBlock();
        break;
    default: // Never written, which includes the user's own calibration.
        break;
    }
    block.resize(protocol::kMemoryBlockSize, std::byte{0xFF});
    return block;
}

Bytes MakeReply(std::span<const std::byte> command, std::span<const std::byte> data)
{
    // 0xF8 is what published USB replies contain, where Bluetooth ones have 0x78.
    Bytes reply{command[0],  std::byte{0x01}, command[2],  command[3],
                std::byte{}, std::byte{0xF8}, std::byte{}, std::byte{}};
    Append(reply, data);
    return reply;
}

Bytes MemoryAt(const protocol::ControllerData* data, unsigned number, std::uint32_t address)
{
    if (data != nullptr)
    {
        if (const auto found = data->BlockAt(address); found)
        {
            return ToByteVector(*found);
        }
    }
    return MadeUpBlock(address, number);
}

std::optional<InputReportKind> ToInputReportKind(std::byte id)
{
    for (const auto kind : {InputReportKind::Common, InputReportKind::ProController})
    {
        if (std::byte{std::to_underlying(kind)} == id)
        {
            return kind;
        }
    }
    return std::nullopt;
}

std::optional<Bytes> ReadMemory(std::span<const std::byte> command,
                                const protocol::ControllerData* controllerData, unsigned number)
{
    const auto data = command.subspan(protocol::kCommandHeaderSize);
    if (data.size() != 8)
    {
        return std::nullopt;
    }
    const std::uint32_t address =
        At(data, 4) | (At(data, 5) << 8U) | (At(data, 6) << 16U) | (At(data, 7) << 24U);
    Bytes result;
    AppendLittle32(result, protocol::kMemoryBlockSize);
    AppendLittle32(result, address);
    Append(result, MemoryAt(controllerData, number, address));
    return MakeReply(command, result);
}

bool IsWellFormed(std::span<const std::byte> command)
{
    return command.size() >= protocol::kCommandHeaderSize &&
           command[1] == protocol::kCommandRequest &&
           command.size() - protocol::kCommandHeaderSize == At(command, 5);
}

} // namespace

CommandResponder::CommandResponder(std::shared_ptr<const protocol::ControllerData> data,
                                   unsigned number)
    : data_(std::move(data)), number_(number)
{
}

void CommandResponder::Reset()
{
    *this = CommandResponder(std::move(data_), number_);
}

std::optional<std::vector<std::byte>> CommandResponder::AcknowledgeUnknown(
    std::span<const std::byte> command)
{
    if (!IsWellFormed(command))
    {
        return std::nullopt;
    }
    switch (At(command, 0))
    {
    case 0x02: // Memory.
    case 0x03: // Connection, which includes stored pairings.
    case 0x0D: // Firmware update.
    case 0x15: // Pairing.
        return std::nullopt;
    default:
        return MakeReply(command, Bytes(4));
    }
}

std::optional<std::vector<std::byte>> CommandResponder::Handle(std::span<const std::byte> command)
{
    if (!IsWellFormed(command))
    {
        return std::nullopt;
    }
    const auto data = command.subspan(protocol::kCommandHeaderSize);
    const auto reply = [command](const auto&... values) {
        return MakeReply(
            command, std::array<std::byte, sizeof...(values)>{static_cast<std::byte>(values)...});
    };

    switch (Key(At(command, 0), At(command, 3)))
    {
    case Key(0x01, 0x0C):
        return reply(0x61, 0x12, 0x50, 0x0D);
    case Key(0x02, 0x01): // Read a block of flash memory.
        return ReadMemory(command, data_.get(), number_);
    case Key(0x03, 0x0A): // Select the input report.
        return SelectReport(data) ? std::optional(reply()) : std::nullopt;
    case Key(0x03, 0x0D): // Start sending input.
        inputStarted_ = true;
        return reply(1, 0, 0, 0);
    case Key(0x07, 0x01):
        return reply(0);
    case Key(0x01, 0x01): // SDL sends this one, but no reply is published. We only acknowledge it.
    case Key(0x08, 0x02): // Charging grip buttons.
    case Key(0x0A, 0x08): // Vibration setup.
        return reply();
    case Key(0x09, 0x07): // Player lights.
        if (data.empty())
        {
            return std::nullopt;
        }
        playerLights_ = static_cast<std::uint8_t>(At(data, 0) & 0x0FU);
        return reply();
    case Key(0x10, 0x01): // Firmware version, if a real controller gave us one.
        return data_ && !data_->firmware.empty()
                   ? std::optional(MakeReply(command, data_->firmware))
                   : std::nullopt;
    case Key(0x0C, 0x02): // Allow features.
    case Key(0x0C, 0x04): // Enable features.
    case Key(0x0C, 0x05): // Disable features.
        return ChangeFeatures(static_cast<std::uint8_t>(At(command, 3)), data)
                   ? std::optional(reply(0, 0, 0, 0))
                   : std::nullopt;
    case Key(0x11, 0x01):
        return reply(1, 0, 0, 0);
    default:
        return std::nullopt;
    }
}

bool CommandResponder::SelectReport(std::span<const std::byte> data)
{
    const auto kind = data.empty() ? std::nullopt : ToInputReportKind(data[0]);
    if (!kind)
    {
        return false;
    }
    selectedReport_ = *kind;
    return true;
}

bool CommandResponder::ChangeFeatures(std::uint8_t subcommand, std::span<const std::byte> data)
{
    if (data.empty())
    {
        return false;
    }
    const auto features = std::to_integer<std::uint8_t>(data[0]);
    if (subcommand == 0x02)
    {
        featureMask_ = features;
    }
    else if (subcommand == 0x04)
    {
        // Replaces the earlier choice: SDL turns motion off by sending the others again.
        enabledFeatures_ = static_cast<std::uint8_t>(features & featureMask_);
    }
    else
    {
        enabledFeatures_ &= static_cast<std::uint8_t>(~(features & featureMask_));
    }
    return true;
}

bool CommandResponder::IsInputStarted() const
{
    return inputStarted_;
}

InputReportKind CommandResponder::SelectedReport() const
{
    return selectedReport_;
}

std::uint8_t CommandResponder::EnabledFeatures() const
{
    return enabledFeatures_;
}

std::optional<std::uint8_t> CommandResponder::PlayerLights() const
{
    return playerLights_;
}

} // namespace switch2::emulation
