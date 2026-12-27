#include "switch2/emulation/usbip_session.h"

#include "byte_writer.h"

#include "switch2/emulation/descriptors.h"
#include "switch2/emulation/virtual_controller.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <vector>

namespace switch2::emulation
{
namespace
{

constexpr std::uint32_t kVersion = 0x0111;
constexpr std::uint32_t kListRequest = 0x8005;
constexpr std::uint32_t kListReply = 0x0005;
constexpr std::uint32_t kImportRequest = 0x8003;
constexpr std::uint32_t kImportReply = 0x0003;
constexpr std::size_t kHandshakeHeaderSize = 8;
constexpr std::size_t kBusIdSize = 32;

constexpr std::uint32_t kSubmit = 1;
constexpr std::uint32_t kUnlink = 2;
constexpr std::uint32_t kSubmitReply = 3;
constexpr std::uint32_t kUnlinkReply = 4;
constexpr std::size_t kUrbHeaderSize = 48;

// Linux error numbers, which the protocol uses on every system.
constexpr std::int32_t kStalled = -32;
constexpr std::int32_t kCancelled = -104;

// Far more than this device needs. Larger claims end the connection.
constexpr std::uint32_t kMaximumTransfer = 64 * 1024;
constexpr std::size_t kMaximumPendingReads = 256;

std::uint32_t ReadBig16(std::span<const std::byte> bytes, std::size_t offset)
{
    return (std::to_integer<std::uint32_t>(bytes[offset]) << 8U) |
           std::to_integer<std::uint32_t>(bytes[offset + 1]);
}

std::uint32_t ReadBig32(std::span<const std::byte> bytes, std::size_t offset)
{
    return (ReadBig16(bytes, offset) << 16U) | ReadBig16(bytes, offset + 2);
}

std::uint16_t ReadLittle16(std::span<const std::byte> bytes, std::size_t offset)
{
    return static_cast<std::uint16_t>(std::to_integer<unsigned>(bytes[offset]) |
                                      (std::to_integer<unsigned>(bytes[offset + 1]) << 8U));
}

void AppendHandshakeHeader(Bytes& output, std::uint32_t code, std::uint32_t status)
{
    AppendBig16(output, kVersion);
    AppendBig16(output, code);
    AppendBig32(output, status);
}

void AppendDeviceRecord(Bytes& output)
{
    AppendPadded(output, "/procon2-steam-bridge/virtual/1-1", 256);
    AppendPadded(output, kBusId, kBusIdSize);
    AppendBig32(output, 1); // Bus number.
    AppendBig32(output, 1); // Device number.
    AppendBig32(output, 2); // Full speed.
    AppendBig16(output, kVendorId);
    AppendBig16(output, kProductId);
    AppendBig16(output, kDeviceRevision);
    AppendZeros(output, 3); // Class is set by each interface.
    AppendByte(output, 1);  // Current configuration.
    AppendByte(output, 1);  // Number of configurations.
    AppendByte(output, kInterfaceCount);
}

void AppendSubmitReply(Bytes& output, std::uint32_t sequence, std::int32_t status,
                       std::uint32_t actualLength, std::span<const std::byte> data)
{
    AppendBig32(output, kSubmitReply);
    AppendBig32(output, sequence);
    AppendZeros(output, 12); // Device, direction and endpoint are not used in replies.
    AppendBig32(output, std::bit_cast<std::uint32_t>(status));
    AppendBig32(output, actualLength);
    AppendZeros(output, 20);
    Append(output, data);
}

void AppendRead(Bytes& output, std::uint32_t sequence, std::span<const std::byte> data)
{
    AppendSubmitReply(output, sequence, 0, static_cast<std::uint32_t>(data.size()), data);
}

} // namespace

struct UsbipSession::UrbHeader
{
    std::uint32_t sequence{};
    bool isRead{};
    std::uint32_t endpoint{};
    std::uint32_t length{};
    SetupPacket setup; // Only for endpoint 0.

    // Nothing if it is not a transfer that this device allows.
    static std::optional<UrbHeader> Parse(std::span<const std::byte, kUrbHeaderSize> header);
};

std::optional<UsbipSession::UrbHeader> UsbipSession::UrbHeader::Parse(
    std::span<const std::byte, kUrbHeaderSize> header)
{
    const std::uint32_t command = ReadBig32(header, 0);
    const std::uint32_t direction = ReadBig32(header, 12);
    const std::uint32_t length = ReadBig32(header, 24);
    const std::uint32_t packets = ReadBig32(header, 32);
    // This device has no isochronous endpoints, which are the only ones that count packets.
    const bool isIsochronous = packets != 0 && packets != 0xFFFFFFFFU;
    if (command != kSubmit || direction > 1 || length > kMaximumTransfer || isIsochronous)
    {
        return std::nullopt;
    }
    const auto setup = header.subspan<40>();
    return UrbHeader{.sequence = ReadBig32(header, 4),
                     .isRead = direction == 1,
                     .endpoint = ReadBig32(header, 16),
                     .length = length,
                     .setup = {.requestType = std::to_integer<std::uint8_t>(setup[0]),
                               .request = std::to_integer<std::uint8_t>(setup[1]),
                               .value = ReadLittle16(setup, 2),
                               .index = ReadLittle16(setup, 4),
                               .length = ReadLittle16(setup, 6)}};
}

std::vector<std::byte> UsbipSession::Receive(std::span<const std::byte> data)
{
    Bytes output;
    if (phase_ == Phase::Finished)
    {
        return output;
    }
    Append(input_, data);
    std::span<const std::byte> rest(input_);
    while (phase_ != Phase::Finished)
    {
        const std::size_t used =
            phase_ == Phase::Handshake ? HandleHandshake(rest, output) : HandleUrb(rest, output);
        if (used == 0)
        {
            break;
        }
        rest = rest.subspan(used);
    }
    input_.erase(input_.begin(),
                 input_.begin() + static_cast<std::ptrdiff_t>(input_.size() - rest.size()));
    return output;
}

std::size_t UsbipSession::HandleHandshake(std::span<const std::byte> input,
                                          std::vector<std::byte>& output)
{
    if (input.size() < kHandshakeHeaderSize)
    {
        return 0;
    }
    const std::uint32_t code = ReadBig16(input, 2);
    if (ReadBig16(input, 0) != kVersion || (code != kListRequest && code != kImportRequest))
    {
        phase_ = Phase::Finished;
        return 0;
    }
    if (code == kListRequest)
    {
        AppendHandshakeHeader(output, kListReply, 0);
        AppendBig32(output, 1); // One device.
        AppendDeviceRecord(output);
        Append(output, ToByteVector(std::array{0x03, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00}));
        phase_ = Phase::Finished;
        return kHandshakeHeaderSize;
    }

    if (input.size() < kHandshakeHeaderSize + kBusIdSize)
    {
        return 0;
    }
    Bytes expected;
    AppendPadded(expected, kBusId, kBusIdSize);
    const bool found =
        std::ranges::equal(input.subspan(kHandshakeHeaderSize, kBusIdSize), expected);
    AppendHandshakeHeader(output, kImportReply, found ? 0 : 1);
    if (found)
    {
        AppendDeviceRecord(output);
    }
    phase_ = found ? Phase::Attached : Phase::Finished;
    return kHandshakeHeaderSize + kBusIdSize;
}

std::size_t UsbipSession::HandleUrb(std::span<const std::byte> input,
                                    std::vector<std::byte>& output)
{
    if (input.size() < kUrbHeaderSize)
    {
        return 0;
    }
    const auto header = input.first<kUrbHeaderSize>();
    if (ReadBig32(header, 0) == kUnlink)
    {
        const bool cancelled = Unlink(ReadBig32(header, 20));
        AppendBig32(output, kUnlinkReply);
        AppendBig32(output, ReadBig32(header, 4));
        AppendZeros(output, 12);
        AppendBig32(output, std::bit_cast<std::uint32_t>(cancelled ? kCancelled : 0));
        AppendZeros(output, 24);
        return kUrbHeaderSize;
    }

    const auto urb = UrbHeader::Parse(header);
    if (!urb)
    {
        phase_ = Phase::Finished;
        return 0;
    }
    const std::size_t dataSize = urb->isRead ? 0 : urb->length;
    if (input.size() < kUrbHeaderSize + dataSize)
    {
        return 0;
    }
    Submit(*urb, input.subspan(kUrbHeaderSize, dataSize), output);
    SendCommandReplies(output);
    return kUrbHeaderSize + dataSize;
}

void UsbipSession::Submit(const UrbHeader& urb, std::span<const std::byte> data,
                          std::vector<std::byte>& output)
{
    const auto& [sequence, isRead, endpoint, length, setup] = urb;

    if (endpoint == 0)
    {
        auto result = controller_.HandleControl(setup, data);
        if (!result)
        {
            AppendSubmitReply(output, sequence, kStalled, 0, {});
        }
        else if (isRead)
        {
            result->resize(std::min<std::size_t>(result->size(), length));
            AppendRead(output, sequence, *result);
        }
        else
        {
            AppendSubmitReply(output, sequence, 0, length, {});
        }
        return;
    }
    if (isRead && endpoint == kHidEndpoint)
    {
        Queue(inputReads_, {.sequence = sequence, .length = length});
        return;
    }
    if (isRead && endpoint == kCommandEndpoint)
    {
        Queue(commandReads_, {.sequence = sequence, .length = length});
        return;
    }
    const bool accepted = !isRead && endpoint <= kCommandEndpoint &&
                          controller_.HandleOut(static_cast<std::uint8_t>(endpoint), data);
    AppendSubmitReply(output, sequence, accepted ? 0 : kStalled, accepted ? length : 0, {});
}

void UsbipSession::Queue(std::deque<PendingRead>& reads, PendingRead read)
{
    if (reads.size() >= kMaximumPendingReads)
    {
        phase_ = Phase::Finished;
        return;
    }
    reads.push_back(read);
}

bool UsbipSession::Unlink(std::uint32_t sequence)
{
    const auto matches = [sequence](const PendingRead& read) { return read.sequence == sequence; };
    return std::erase_if(inputReads_, matches) + std::erase_if(commandReads_, matches) > 0;
}

void UsbipSession::SendCommandReplies(std::vector<std::byte>& output)
{
    while (!commandReads_.empty())
    {
        const auto reply = controller_.TakeCommandReply(commandReads_.front().length);
        if (!reply)
        {
            return;
        }
        AppendRead(output, commandReads_.front().sequence, *reply);
        commandReads_.pop_front();
    }
}

std::vector<std::byte> UsbipSession::Tick()
{
    Bytes output;
    if (phase_ != Phase::Attached || inputReads_.empty())
    {
        return output;
    }
    if (auto report = controller_.NextInputReport(); report)
    {
        report->resize(std::min<std::size_t>(report->size(), inputReads_.front().length));
        AppendRead(output, inputReads_.front().sequence, *report);
        inputReads_.pop_front();
    }
    return output;
}

bool UsbipSession::IsFinished() const
{
    return phase_ == Phase::Finished;
}

bool UsbipSession::IsAttached() const
{
    return phase_ == Phase::Attached;
}

VirtualController& UsbipSession::Controller()
{
    return controller_;
}

} // namespace switch2::emulation
