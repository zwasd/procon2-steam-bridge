#include "switch2/emulation/virtual_controller.h"

#include "byte_writer.h"
#include "switch2/emulation/descriptors.h"
#include "switch2/emulation/pro_input_report.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <utility>

namespace switch2::emulation
{
namespace
{

// A host that misbehaves must not make these grow without limit.
constexpr std::size_t kMaximumReplies = 64;
constexpr std::size_t kMaximumMessages = 100;

constexpr unsigned Key(unsigned requestType, unsigned request)
{
    return (requestType << 8U) | request;
}

std::string FormatBytes(std::span<const std::byte> bytes)
{
    std::string text;
    for (const std::byte value : bytes)
    {
        std::format_to(std::back_inserter(text), " {:02x}", std::to_integer<unsigned>(value));
    }
    return text;
}

} // namespace

std::optional<std::vector<std::byte>> VirtualController::GetDescriptor(const SetupPacket& setup)
{
    const auto index = static_cast<std::uint8_t>(setup.value & 0xFFU);
    switch (setup.value >> 8U)
    {
    case 0x01:
        return DeviceDescriptor();
    case 0x02:
        return index == 0 ? std::optional(ConfigurationDescriptor()) : std::nullopt;
    case 0x03:
        return StringDescriptor(index);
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
        if (!rumbleSeen_)
        {
            rumbleSeen_ = true;
            Report("the host sent its first output report (rumble)");
        }
        return true;
    }
    return false;
}

void VirtualController::HandleCommand(std::span<const std::byte> command)
{
    const bool wasStarted = responder_.IsInputStarted();
    const auto reply = responder_.Handle(command);
    if (!reply)
    {
        Report("unrecognised command, not answered:" + FormatBytes(command));
        return;
    }
    Report("command:" + FormatBytes(command));
    if (!wasStarted && responder_.IsInputStarted())
    {
        Report(std::format("the host started input report {:02x}", responder_.SelectedReport()));
    }
    for (std::span<const std::byte> rest(*reply); !rest.empty();)
    {
        if (replies_.size() >= kMaximumReplies)
        {
            Report("reply dropped, because the host is not reading");
            return;
        }
        const auto packet = rest.first(std::min(rest.size(), kPacketSize));
        replies_.emplace_back(packet.begin(), packet.end());
        rest = rest.subspan(packet.size());
    }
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
    if (!responder_.IsInputStarted())
    {
        return std::nullopt;
    }
    if (responder_.SelectedReport() == 0x05)
    {
        return MakeCommonReport(state_);
    }
    return MakeProReport(state_, counter_++, responder_.EnabledFeatures());
}

void VirtualController::SetState(const protocol::CommonInputReport& state)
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
