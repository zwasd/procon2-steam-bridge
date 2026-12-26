#include "switch2/emulation/virtual_controller.h"

#include "byte_writer.h"

#include "switch2/emulation/descriptors.h"
#include "switch2/emulation/motion_packet.h"
#include "switch2/emulation/pro_input_report.h"
#include "switch2/protocol/command.h"
#include "switch2/protocol/controller_data.h"
#include "switch2/protocol/input_report.h"
#include "switch2/protocol/memory_map.h"
#include "switch2/protocol/rumble.h"
#include "switch2/protocol/stick_calibration.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace switch2::emulation
{
namespace
{

// A host that misbehaves must not fill the memory or the screen.
constexpr std::size_t kMaximumMessages = 100;
constexpr std::size_t kMaximumPrintedBytes = 64;

constexpr unsigned Key(unsigned requestType, unsigned request)
{
    return (requestType << 8U) | request;
}

std::string FormatBytes(std::span<const std::byte> bytes)
{
    std::string text;
    for (const std::byte value : bytes.first(std::min(bytes.size(), kMaximumPrintedBytes)))
    {
        std::format_to(std::back_inserter(text), " {:02x}", std::to_integer<unsigned>(value));
    }
    if (bytes.size() > kMaximumPrintedBytes)
    {
        std::format_to(std::back_inserter(text), " ... ({} bytes)", bytes.size());
    }
    return text;
}

} // namespace

std::optional<std::vector<std::byte>> VirtualController::GetDescriptor(
    const SetupPacket& setup) const
{
    const auto index = static_cast<std::uint8_t>(setup.value & 0xFFU);
    switch (setup.value >> 8U)
    {
    case 0x01:
        return DeviceDescriptor();
    case 0x02:
        return index == 0 ? std::optional(ConfigurationDescriptor()) : std::nullopt;
    case 0x03:
        return StringDescriptor(index, number_);
    default: // Includes the descriptors that only faster devices have.
        return std::nullopt;
    }
}

std::optional<std::vector<std::byte>> VirtualController::HandleStandard(const SetupPacket& setup)
{
    switch (Key(setup.requestType, setup.request))
    {
    case Key(0x80, 0x06):
        return GetDescriptor(setup);
    case Key(0x81, 0x06): // HID descriptors belong to the interface.
        if (setup.index != kHidInterface)
        {
            return std::nullopt;
        }
        if (setup.value == 0x2200)
        {
            return HidReportDescriptor();
        }
        return setup.value == 0x2100 ? std::optional(HidDescriptor()) : std::nullopt;
    case Key(0x80, 0x00): // Status: self-powered.
        return Bytes{std::byte{1}, std::byte{0}};
    case Key(0x81, 0x00):
    case Key(0x82, 0x00):
        return Bytes(2);
    case Key(0x80, 0x08):
        return Bytes{std::byte{configuration_}};
    case Key(0x00, 0x09):
        if (setup.value > 1)
        {
            return std::nullopt;
        }
        configuration_ = static_cast<std::uint8_t>(setup.value);
        return Bytes{};
    case Key(0x81, 0x0A):
        return Bytes(1);
    case Key(0x01, 0x0B): // Each interface has only its default setting.
        return setup.value == 0 && setup.index < kInterfaceCount ? std::optional(Bytes{})
                                                                 : std::nullopt;
    case Key(0x23, 0x03): // USB/IP clients send a port reset to the device itself.
        if (setup.value != 0x0004)
        {
            return std::nullopt;
        }
        Reset();
        return Bytes{};
    case Key(0x02, 0x01): // Clear an endpoint halt.
    case Key(0x21, 0x0A): // Set the HID idle rate.
        return Bytes{};
    default:
        return std::nullopt;
    }
}

std::optional<std::vector<std::byte>> VirtualController::HandleControl(
    const SetupPacket& setup, std::span<const std::byte> data)
{
    std::optional<Bytes> result;
    const bool asksForMicrosoftDescriptor =
        (setup.requestType == 0xC0 || setup.requestType == 0xC1) &&
        setup.request == kMicrosoftVendorCode;
    if (asksForMicrosoftDescriptor && setup.index == 0x0004)
    {
        result = MicrosoftCompatibleIdDescriptor();
    }
    else if (asksForMicrosoftDescriptor && setup.index == 0x0005 &&
             setup.value == kCommandInterface)
    {
        result = MicrosoftPropertiesDescriptor();
    }
    else if (setup.requestType == 0x21 && setup.request == 0x09 && setup.index == kHidInterface)
    {
        // An output report sent through the control endpoint.
        result = HandleOut(kHidEndpoint, data) ? std::optional(Bytes{}) : std::nullopt;
    }
    else
    {
        result = HandleStandard(setup);
    }

    if (!result)
    {
        Report(std::format("refused control request {:02x} {:02x}, value {:04x}, index {:04x}",
                           setup.requestType, setup.request, setup.value, setup.index));
        return std::nullopt;
    }
    if (result->size() > setup.length)
    {
        result->resize(setup.length);
    }
    return result;
}

bool VirtualController::HandleOut(std::uint8_t endpoint, std::span<const std::byte> data)
{
    if (endpoint == kCommandEndpoint)
    {
        HandleCommand(data);
        return true;
    }
    if (endpoint == kHidEndpoint)
    {
        HandleRumble(data);
        return true;
    }
    return false;
}

// Says only once per kind what arrived, because there can be 80 of these each second.
void VirtualController::HandleRumble(std::span<const std::byte> report)
{
    const auto rumble = protocol::ParseUsbRumbleReport(report);
    bool& seen = rumble ? rumbleSeen_ : unknownRumbleSeen_;
    if (!std::exchange(seen, true))
    {
        Report((rumble ? "first rumble:" : "unknown rumble, not passed on:") + FormatBytes(report));
    }
    if (rumble)
    {
        rumble_ = rumble;
    }
}

void VirtualController::HandleCommand(std::span<const std::byte> command)
{
    // Each command has one reply. If the host gave up on the last one, it must not read it now.
    replies_.clear();
    const bool wasStarted = responder_.IsInputStarted();
    auto reply = responder_.Handle(command);
    const bool recognised = reply.has_value();
    if (!recognised)
    {
        reply = CommandResponder::AcknowledgeUnknown(command);
    }
    Report((recognised ? "command:"
            : reply    ? "unrecognised command, only acknowledged:"
                       : "unrecognised command, not answered:") +
           FormatBytes(command));
    if (!reply)
    {
        return;
    }
    if (!wasStarted && responder_.IsInputStarted())
    {
        Report(std::format("the host started input report {:02x}",
                           std::to_underlying(responder_.SelectedReport())));
    }
    for (std::span<const std::byte> rest(*reply); !rest.empty();)
    {
        const auto packet = rest.first(std::min(rest.size(), kPacketSize));
        replies_.emplace_back(packet.begin(), packet.end());
        rest = rest.subspan(packet.size());
    }
}

// The input state stays, because it belongs to the real controller.
void VirtualController::Reset()
{
    responder_.Reset();
    forwarded_.reset();
    replies_.clear();
    lastMotionTicks_.reset();
    configuration_ = 0;
    counter_ = 0;
    rumble_ = protocol::MakeRumble(0);
    rumbleSeen_ = false;
    unknownRumbleSeen_ = false;
    Report("the host reset the controller");
}

std::optional<std::vector<std::byte>> VirtualController::TakeCommandReply(std::size_t maximumSize)
{
    if (replies_.empty())
    {
        return std::nullopt;
    }
    // As on real USB, a transfer ends when it is full or after a packet that is not.
    Bytes result;
    while (!replies_.empty() && result.size() < maximumSize)
    {
        Bytes packet = std::move(replies_.front());
        replies_.pop_front();
        const bool isLast = packet.size() < kPacketSize;
        packet.resize(std::min(packet.size(), maximumSize - result.size()));
        Append(result, packet);
        if (isLast)
        {
            break;
        }
    }
    return result;
}

std::optional<std::vector<std::byte>> VirtualController::NextInputReport()
{
    const auto forwarded = std::exchange(forwarded_, std::nullopt);
    if (!responder_.IsInputStarted())
    {
        return std::nullopt;
    }
    if (forwarded)
    {
        if (forwarded->kind != responder_.SelectedReport())
        {
            return std::nullopt; // Sent before the host changed its choice.
        }
        Bytes report{std::byte{std::to_underlying(forwarded->kind)}};
        Append(report, forwarded->body);
        report.resize(kPacketSize);
        return report;
    }
    if (responder_.SelectedReport() == protocol::InputReportKind::Common)
    {
        return MakeCommonReport(state_.input, responder_.EnabledFeatures());
    }
    const auto motion = NextMotionPacket();
    return MakeProReport(state_.input, counter_++, responder_.EnabledFeatures(), motion);
}

// Empty if motion is off or nothing new has arrived. A real controller also sends reports without
// motion data.
std::vector<std::byte> VirtualController::NextMotionPacket()
{
    const auto& motion = state_.motion;
    if (!motion.isPresent || (responder_.EnabledFeatures() & protocol::kMotionFeature) == 0 ||
        lastMotionTicks_ == motion.ticks)
    {
        return {};
    }
    const std::uint32_t elapsed = lastMotionTicks_ ? motion.ticks - *lastMotionTicks_ : 1;
    lastMotionTicks_ = motion.ticks;
    return MakeMotionPacket(motion, elapsed);
}

std::optional<protocol::Rumble> VirtualController::TakeRumble()
{
    return std::exchange(rumble_, std::nullopt);
}

void VirtualController::UseControllerData(std::shared_ptr<const protocol::ControllerData> data)
{
    resting_ = kResting;
    if (data)
    {
        // The factory centre. It can differ slightly from the user's own calibration.
        const auto centre = [&data](std::uint32_t address, protocol::StickPosition& stick) {
            const auto block = data->BlockAt(address);
            if (!block)
            {
                return;
            }
            if (const auto calibration = protocol::ParseStickCalibration(*block); calibration)
            {
                stick = {.x = calibration->x.centre, .y = calibration->y.centre};
            }
        };
        centre(protocol::kLeftStickCalibrationAddress, resting_.input.leftStick);
        centre(protocol::kRightStickCalibrationAddress, resting_.input.rightStick);
    }
    responder_ = CommandResponder(std::move(data), number_);
    SetResting();
}

void VirtualController::Forward(core::RawInput report)
{
    forwarded_ = std::move(report);
}

void VirtualController::SetResting()
{
    state_ = resting_;
}

protocol::InputReportKind VirtualController::SelectedReport() const
{
    return responder_.SelectedReport();
}

std::optional<std::uint8_t> VirtualController::PlayerLights() const
{
    return responder_.PlayerLights();
}

void VirtualController::SetState(const core::ControllerState& state)
{
    state_ = state;
}

std::vector<std::string> VirtualController::TakeMessages()
{
    return std::exchange(messages_, {});
}

void VirtualController::Report(std::string message)
{
    if (messages_.size() < kMaximumMessages)
    {
        messages_.push_back(std::move(message));
    }
}

} // namespace switch2::emulation
