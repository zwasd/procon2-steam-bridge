#include "switch2/bluetooth/connection.h"

#include "switch2/bluetooth/link_monitor.h"
#include "switch2/bluetooth/pairing_crypto.h"
#include "switch2/protocol/command.h"
#include "switch2/protocol/pairing.h"
#include "winrt_support.h"

#include <winrt/Windows.Devices.Bluetooth.GenericAttributeProfile.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <array>
#include <condition_variable>
#include <format>
#include <iterator>
#include <mutex>
#include <string_view>
#include <utility>

namespace switch2::bluetooth
{
namespace
{

using namespace std::chrono_literals;
namespace wdb = winrt::Windows::Devices::Bluetooth;
namespace gatt = winrt::Windows::Devices::Bluetooth::GenericAttributeProfile;

// Published by github.com/ndeadly/switch2_controller_research.
constexpr winrt::guid kInputServiceUuid{"ab7de9be-89fe-49ad-828f-118f09df7fd0"};
constexpr winrt::guid kCommonInputUuid{"ab7de9be-89fe-49ad-828f-118f09df7fd2"};
constexpr winrt::guid kProControllerInputUuid{"7492866c-ec3e-4619-8258-32755ffcc0f8"};
constexpr winrt::guid kCommandUuid{"649d4ac9-8eb7-4e6c-af44-1ea54fe5f005"};
constexpr winrt::guid kCommandReplyUuid{"c765a961-d9d8-4d36-a20a-5315b111836a"};

constexpr winrt::guid kProControllerRumbleUuid{"cc483f51-9258-427d-a939-630c31f72b05"};
// Published by github.com/Akkeoss/Pad2Link, from a recording of what the console writes.
constexpr winrt::guid kReportRateUuid{"679d5510-5a24-4dee-9557-95df80486ecb"};
constexpr std::array kFullReportRate{std::byte{0x85}, std::byte{0x00}};

constexpr auto kConnectTimeout = 20s;
constexpr auto kGattTimeout = 10s;
constexpr auto kListingTimeout = 60s;
constexpr auto kReplyTimeout = 3s;
constexpr auto kRumbleTimeout = 500ms;
constexpr std::size_t kMaximumReplies = 16;

// Outlives the connection if a Windows callback is still running when it closes.
struct SharedState
{
    LinkMonitor link;
    std::mutex callbackMutex;
    InputCallback callback;

    std::mutex replyMutex;
    std::condition_variable replyArrived;
    std::vector<std::vector<std::byte>> replies;
};

std::string FormatBytes(std::span<const std::byte> bytes)
{
    std::string text;
    for (const std::byte value : bytes)
    {
        std::format_to(std::back_inserter(text), " {:02x}", std::to_integer<unsigned>(value));
    }
    return text;
}

winrt::Windows::Storage::Streams::Buffer ToBuffer(std::span<const std::byte> bytes)
{
    winrt::Windows::Storage::Streams::Buffer buffer(static_cast<std::uint32_t>(bytes.size()));
    buffer.Length(buffer.Capacity());
    std::ranges::copy(bytes,
                      std::as_writable_bytes(std::span(buffer.data(), buffer.Length())).begin());
    return buffer;
}

std::string FormatUuid(const winrt::guid& uuid)
{
    // Windows formats these as "{...}".
    const std::string text = winrt::to_string(winrt::to_hstring(uuid));
    return text.substr(1, text.size() - 2);
}

std::expected<void, BluetoothError> CheckStatus(gatt::GattCommunicationStatus status,
                                                std::string_view what)
{
    auto code = BluetoothErrorCode::SystemError;
    switch (status)
    {
    case gatt::GattCommunicationStatus::Success:
        return {};
    case gatt::GattCommunicationStatus::Unreachable:
        code = BluetoothErrorCode::DeviceUnreachable;
        break;
    case gatt::GattCommunicationStatus::ProtocolError:
        code = BluetoothErrorCode::ProtocolError;
        break;
    case gatt::GattCommunicationStatus::AccessDenied:
        code = BluetoothErrorCode::AccessDenied;
        break;
    }
    return std::unexpected(BluetoothError{.code = code, .detail = std::string(what)});
}

std::vector<std::string> DescribeProperties(gatt::GattCharacteristicProperties properties)
{
    using enum gatt::GattCharacteristicProperties;
    static constexpr std::array names{
        std::pair{Read, "read"},
        std::pair{Write, "write"},
        std::pair{WriteWithoutResponse, "write-without-response"},
        std::pair{Notify, "notify"},
        std::pair{Indicate, "indicate"},
    };
    std::vector<std::string> result;
    for (const auto& [property, name] : names)
    {
        if ((properties & property) == property)
        {
            result.emplace_back(name);
        }
    }
    return result;
}

// Limits the whole listing, however many items the device claims to have.
class ListingLimit
{
  public:
    explicit ListingLimit(std::stop_token stopToken) : stopToken_(std::move(stopToken)) {}

    template <typename Operation> auto Wait(const Operation& operation, std::string what) const
    {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline_ - std::chrono::steady_clock::now());
        return Await(operation, std::clamp<std::chrono::milliseconds>(remaining, 0ms, kGattTimeout),
                     std::move(what), stopToken_);
    }

    [[nodiscard]] bool Reached() const
    {
        return stopToken_.stop_requested() || std::chrono::steady_clock::now() >= deadline_;
    }

  private:
    std::stop_token stopToken_;
    std::chrono::steady_clock::time_point deadline_ =
        std::chrono::steady_clock::now() + kListingTimeout;
};

std::expected<std::vector<GattDescriptorInfo>, BluetoothError> DescribeDescriptors(
    const gatt::GattCharacteristic& characteristic, const ListingLimit& limit)
{
    const auto result =
        limit.Wait(characteristic.GetDescriptorsAsync(wdb::BluetoothCacheMode::Uncached),
                   "listing descriptors");
    if (!result)
    {
        return std::unexpected(result.error());
    }
    if (const auto status = CheckStatus(result->Status(), "listing descriptors"); !status)
    {
        return std::unexpected(status.error());
    }
    std::vector<GattDescriptorInfo> descriptors;
    for (const auto& descriptor : result->Descriptors())
    {
        descriptors.push_back(
            {.uuid = FormatUuid(descriptor.Uuid()), .handle = descriptor.AttributeHandle()});
    }
    return descriptors;
}

GattCharacteristicInfo DescribeCharacteristic(const gatt::GattCharacteristic& characteristic,
                                              const ListingLimit& limit)
{
    GattCharacteristicInfo info{.uuid = FormatUuid(characteristic.Uuid()),
                                .handle = characteristic.AttributeHandle(),
                                .properties =
                                    DescribeProperties(characteristic.CharacteristicProperties()),
                                .descriptors = {},
                                .error = {}};
    try
    {
        if (auto descriptors = DescribeDescriptors(characteristic, limit); descriptors)
        {
            info.descriptors = std::move(*descriptors);
        }
        else
        {
            info.error = descriptors.error();
        }
    }
    catch (const winrt::hresult_error& error)
    {
        info.error = ToError(error);
    }
    return info;
}

std::expected<std::vector<GattCharacteristicInfo>, BluetoothError> DescribeCharacteristics(
    const gatt::GattDeviceService& service, const ListingLimit& limit)
{
    const auto result =
        limit.Wait(service.GetCharacteristicsAsync(wdb::BluetoothCacheMode::Uncached),
                   "listing characteristics");
    if (!result)
    {
        return std::unexpected(result.error());
    }
    if (const auto status = CheckStatus(result->Status(), "listing characteristics"); !status)
    {
        return std::unexpected(status.error());
    }
    std::vector<GattCharacteristicInfo> characteristics;
    for (const auto& characteristic : result->Characteristics())
    {
        if (limit.Reached())
        {
            break;
        }
        characteristics.push_back(DescribeCharacteristic(characteristic, limit));
    }
    return characteristics;
}

// Ready to send commands. Stops listening for replies when it is destroyed.
struct CommandChannel
{
    gatt::GattCharacteristic commands{nullptr};
    gatt::GattCharacteristic replies{nullptr};
    gatt::GattCharacteristic::ValueChanged_revoker handler;
};

} // namespace

struct ControllerConnection::Impl
{
    wdb::BluetoothLEDevice device{nullptr};
    gatt::GattSession session{nullptr};
    // Windows drops the faster connection setting if this object is released.
    wdb::BluetoothLEPreferredConnectionParametersRequest parameterRequest{nullptr};
    std::vector<gatt::GattDeviceService> services;
    gatt::GattCharacteristic inputCharacteristic{nullptr};
    gatt::GattCharacteristic rumbleCharacteristic{nullptr};
    winrt::event_token inputToken{};
    winrt::event_token statusToken{};
    std::shared_ptr<SharedState> shared = std::make_shared<SharedState>();
    std::stop_token stopToken;
    bool fasterLinkAccepted{};
    bool reportRateAccepted{true};
    std::optional<CommandChannel> channel; // Opened by the first command.

    std::expected<void, BluetoothError> Connect(const DiscoveredController& controller);
    void RequestFasterLink();
    std::expected<gatt::GattCharacteristic, BluetoothError> FindCharacteristic(
        const winrt::guid& wanted, const std::string& what) const;
    std::expected<const CommandChannel*, BluetoothError> OpenCommandChannel();
    void RequestReportRate();
    // Both return the reply, once the controller has accepted the command.
    std::expected<std::vector<std::byte>, BluetoothError> SendCommand(
        std::span<const std::byte> command);
    std::expected<std::vector<std::byte>, BluetoothError> WaitForReply(
        std::span<const std::byte> command) const;
    std::expected<void, BluetoothError> EnableMotion();
    std::expected<protocol::StickCalibration, BluetoothError> ReadStickCalibration(
        protocol::Stick stick);
    std::expected<StickCalibrations, BluetoothError> ReadStickCalibration();
    std::expected<protocol::RotationOffset, BluetoothError> ReadRotationOffset();
    std::expected<protocol::ControllerData, BluetoothError> ReadControllerData();
    std::expected<std::vector<std::uint64_t>, BluetoothError> ReadPairedHosts();
    std::expected<void, BluetoothError> PairWith(std::uint64_t hostAddress);
    std::expected<void, BluetoothError> SendRumble(const protocol::RumbleReport& report);
    std::expected<void, BluetoothError> Subscribe(protocol::InputReportKind kind,
                                                  InputCallback callback);
    void StopInput() noexcept;
    void Close() noexcept;
};

std::expected<void, BluetoothError> ControllerConnection::Impl::Connect(
    const DiscoveredController& controller)
{
    const auto addressType = controller.isRandomAddress ? wdb::BluetoothAddressType::Random
                                                        : wdb::BluetoothAddressType::Public;
    const auto found =
        Await(wdb::BluetoothLEDevice::FromBluetoothAddressAsync(controller.address, addressType),
              kConnectTimeout, "finding the controller", stopToken);
    if (!found)
    {
        return std::unexpected(found.error());
    }
    if (!*found)
    {
        return std::unexpected(BluetoothError{.code = BluetoothErrorCode::DeviceUnreachable,
                                              .detail = "the controller stopped advertising"});
    }
    device = *found;
    statusToken = device.ConnectionStatusChanged(
        [state = shared](const wdb::BluetoothLEDevice& sender, const auto& /*arguments*/) {
            state->link.OnStatusChanged(sender.ConnectionStatus() ==
                                        wdb::BluetoothConnectionStatus::Connected);
        });

    const auto opened = Await(gatt::GattSession::FromDeviceIdAsync(device.BluetoothDeviceId()),
                              kConnectTimeout, "opening the GATT session", stopToken);
    if (!opened)
    {
        return std::unexpected(opened.error());
    }
    session = *opened;
    session.MaintainConnection(true);

    // Listing services is what makes Windows establish the link.
    const auto result = Await(device.GetGattServicesAsync(wdb::BluetoothCacheMode::Uncached),
                              kConnectTimeout, "connecting to the controller", stopToken);
    if (!result)
    {
        return std::unexpected(result.error());
    }
    if (const auto status = CheckStatus(result->Status(), "connecting to the controller"); !status)
    {
        return std::unexpected(status.error());
    }
    for (const auto& service : result->Services())
    {
        services.push_back(service);
    }
    shared->link.Arm(device.ConnectionStatus() == wdb::BluetoothConnectionStatus::Connected);
    RequestFasterLink();
    return {};
}

void ControllerConnection::Impl::RequestFasterLink()
{
    using Status = wdb::BluetoothLEPreferredConnectionParametersRequestStatus;
    try
    {
        parameterRequest = device.RequestPreferredConnectionParameters(
            wdb::BluetoothLEPreferredConnectionParameters::ThroughputOptimized());
        const auto status = parameterRequest.Status();
        fasterLinkAccepted = status != Status::DeviceNotAvailable && status != Status::AccessDenied;
    }
    catch (const winrt::hresult_error&)
    {
        // The connection still works, only more slowly. The caller can report it.
        fasterLinkAccepted = false;
    }
}

std::expected<gatt::GattCharacteristic, BluetoothError> ControllerConnection::Impl::
    FindCharacteristic(const winrt::guid& wanted, const std::string& what) const
{
    for (const auto& service : services)
    {
        if (service.Uuid() != kInputServiceUuid)
        {
            continue;
        }
        const auto result =
            Await(service.GetCharacteristicsForUuidAsync(wanted, wdb::BluetoothCacheMode::Uncached),
                  kGattTimeout, what, stopToken);
        if (!result)
        {
            return std::unexpected(result.error());
        }
        if (const auto status = CheckStatus(result->Status(), what); !status)
        {
            return std::unexpected(status.error());
        }
        if (result->Characteristics().Size() > 0)
        {
            return result->Characteristics().GetAt(0);
        }
    }
    return std::unexpected(
        BluetoothError{.code = BluetoothErrorCode::NotFound,
                       .detail = "this controller does not offer the characteristic"});
}

// Optional: a failure is only remembered, so that the caller can report it.
void ControllerConnection::Impl::RequestReportRate()
{
    reportRateAccepted = false;
    try
    {
        const auto found = Await(inputCharacteristic.GetDescriptorsForUuidAsync(
                                     kReportRateUuid, wdb::BluetoothCacheMode::Uncached),
                                 kGattTimeout, "finding the report rate", stopToken);
        if (!found || found->Status() != gatt::GattCommunicationStatus::Success ||
            found->Descriptors().Size() == 0)
        {
            return;
        }
        const auto written =
            Await(found->Descriptors().GetAt(0).WriteValueAsync(ToBuffer(kFullReportRate)),
                  kGattTimeout, "setting the report rate", stopToken);
        reportRateAccepted = written && *written == gatt::GattCommunicationStatus::Success;
    }
    catch (const winrt::hresult_error&)
    {
        reportRateAccepted = false;
    }
}

std::expected<void, BluetoothError> ControllerConnection::Impl::Subscribe(
    protocol::InputReportKind kind, InputCallback callback)
{
    StopInput();
    const auto characteristic = FindCharacteristic(kind == protocol::InputReportKind::ProController
                                                       ? kProControllerInputUuid
                                                       : kCommonInputUuid,
                                                   "finding the input characteristic");
    if (!characteristic)
    {
        return std::unexpected(characteristic.error());
    }
    inputCharacteristic = *characteristic;
    {
        const std::scoped_lock lock(shared->callbackMutex);
        shared->callback = std::move(callback);
    }
    inputToken = inputCharacteristic.ValueChanged(
        [state = shared](const auto& /*sender*/, const gatt::GattValueChangedEventArgs& arguments) {
            const auto buffer = arguments.CharacteristicValue();
            const auto bytes = ToBytes(buffer);
            const std::scoped_lock lock(state->callbackMutex);
            // Taken under the lock, so that timestamps match the delivery order.
            const auto receivedAt = std::chrono::steady_clock::now();
            if (state->callback)
            {
                state->callback({.receivedAt = receivedAt, .data = {bytes.begin(), bytes.end()}});
            }
        });

    if (kind == protocol::InputReportKind::ProController)
    {
        RequestReportRate();
    }
    const auto written =
        Await(inputCharacteristic.WriteClientCharacteristicConfigurationDescriptorAsync(
                  gatt::GattClientCharacteristicConfigurationDescriptorValue::Notify),
              kGattTimeout, "turning on input notifications", stopToken);
    if (!written)
    {
        return std::unexpected(written.error());
    }
    return CheckStatus(*written, "turning on input notifications");
}

std::expected<std::vector<std::byte>, BluetoothError> ControllerConnection::Impl::WaitForReply(
    std::span<const std::byte> command) const
{
    const auto deadline = std::chrono::steady_clock::now() + kReplyTimeout;
    std::unique_lock lock(shared->replyMutex);
    while (true)
    {
        for (auto& reply : std::exchange(shared->replies, {}))
        {
            const auto accepted = protocol::CheckReply(command, reply);
            if (accepted)
            {
                return std::move(reply);
            }
            if (accepted.error() == protocol::ReplyError::Rejected)
            {
                return std::unexpected(
                    BluetoothError{.code = BluetoothErrorCode::CommandRejected,
                                   .detail = "the controller replied" + FormatBytes(reply)});
            }
        }
        if (stopToken.stop_requested())
        {
            return std::unexpected(BluetoothError{.code = BluetoothErrorCode::Stopped,
                                                  .detail = "waiting for a command reply"});
        }
        if (std::chrono::steady_clock::now() >= deadline)
        {
            return std::unexpected(BluetoothError{.code = BluetoothErrorCode::Timeout,
                                                  .detail = "waiting for a command reply"});
        }
        // Wakes regularly to notice a stop request.
        shared->replyArrived.wait_for(lock, 50ms);
    }
}

std::expected<std::vector<std::byte>, BluetoothError> ControllerConnection::Impl::SendCommand(
    std::span<const std::byte> command)
{
    const auto opened = OpenCommandChannel();
    if (!opened)
    {
        return std::unexpected(opened.error());
    }
    {
        const std::scoped_lock lock(shared->replyMutex);
        shared->replies.clear();
    }
    const auto sent = Await((*opened)->commands.WriteValueAsync(
                                ToBuffer(command), gatt::GattWriteOption::WriteWithoutResponse),
                            kGattTimeout, "sending a command", stopToken);
    if (!sent)
    {
        return std::unexpected(sent.error());
    }
    if (const auto status = CheckStatus(*sent, "sending a command"); !status)
    {
        return std::unexpected(status.error());
    }
    return WaitForReply(command);
}

std::expected<const CommandChannel*, BluetoothError> ControllerConnection::Impl::
    OpenCommandChannel()
{
    if (channel)
    {
        return &*channel;
    }
    const auto commands = FindCharacteristic(kCommandUuid, "finding the command channel");
    if (!commands)
    {
        return std::unexpected(commands.error());
    }
    const auto replies = FindCharacteristic(kCommandReplyUuid, "finding the reply channel");
    if (!replies)
    {
        return std::unexpected(replies.error());
    }
    auto handler = replies->ValueChanged(
        winrt::auto_revoke,
        [state = shared](const auto& /*sender*/, const gatt::GattValueChangedEventArgs& arguments) {
            const auto buffer = arguments.CharacteristicValue();
            const auto bytes = ToBytes(buffer);
            const std::scoped_lock lock(state->replyMutex);
            if (state->replies.size() < kMaximumReplies)
            {
                state->replies.emplace_back(bytes.begin(), bytes.end());
                state->replyArrived.notify_one();
            }
        });
    const auto subscribed =
        Await(replies->WriteClientCharacteristicConfigurationDescriptorAsync(
                  gatt::GattClientCharacteristicConfigurationDescriptorValue::Notify),
              kGattTimeout, "turning on command replies", stopToken);
    if (!subscribed)
    {
        return std::unexpected(subscribed.error());
    }
    if (const auto status = CheckStatus(*subscribed, "turning on command replies"); !status)
    {
        return std::unexpected(status.error());
    }
    return &channel.emplace(*commands, *replies, std::move(handler));
}

std::expected<void, BluetoothError> ControllerConnection::Impl::EnableMotion()
{
    constexpr std::uint8_t kFeatures =
        protocol::kButtonFeature | protocol::kStickFeature | protocol::kMotionFeature;
    if (const auto masked = SendCommand(protocol::MakeSetFeatureMask(kFeatures)); !masked)
    {
        return std::unexpected(masked.error());
    }
    return SendCommand(protocol::MakeEnableFeatures(kFeatures))
        .transform([](const auto& /*reply*/) {});
}

std::expected<protocol::StickCalibration, BluetoothError> ControllerConnection::Impl::
    ReadStickCalibration(protocol::Stick stick)
{
    const auto reply = SendCommand(protocol::MakeReadStickCalibration(stick));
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

std::expected<StickCalibrations, BluetoothError> ControllerConnection::Impl::ReadStickCalibration()
{
    const auto left = ReadStickCalibration(protocol::Stick::Left);
    if (!left)
    {
        return std::unexpected(left.error());
    }
    const auto right = ReadStickCalibration(protocol::Stick::Right);
    if (!right)
    {
        return std::unexpected(right.error());
    }
    return StickCalibrations{.left = *left, .right = *right};
}

std::expected<protocol::RotationOffset, BluetoothError> ControllerConnection::Impl::
    ReadRotationOffset()
{
    const auto reply = SendCommand(protocol::MakeReadRotationOffset());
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

std::expected<protocol::ControllerData, BluetoothError> ControllerConnection::Impl::
    ReadControllerData()
{
    protocol::ControllerData data;
    for (std::size_t i = 0; i < protocol::kHostMemoryAddresses.size(); ++i)
    {
        const auto reply = SendCommand(protocol::MakeReadHostMemory(i));
        if (reply)
        {
            data.memory.at(i) = protocol::ParseHostMemoryReply(i, *reply);
        }
        else if (const auto code = reply.error().code;
                 shared->link.WasDropped() || (code != BluetoothErrorCode::CommandRejected &&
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
    if (const auto reply = SendCommand(protocol::MakeReadFirmware()); reply)
    {
        data.firmware = protocol::ParseFirmwareReply(*reply).value_or(std::vector<std::byte>{});
    }
    return data;
}

std::expected<std::vector<std::uint64_t>, BluetoothError> ControllerConnection::Impl::
    ReadPairedHosts()
{
    const auto reply = SendCommand(protocol::MakeReadPairedHosts());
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

std::expected<void, BluetoothError> ControllerConnection::Impl::PairWith(std::uint64_t hostAddress)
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

    if (const auto sent = SendCommand(protocol::MakeSendHostAddress(hostAddress)); !sent)
    {
        return std::unexpected(sent.error());
    }
    const auto keyReply = SendCommand(protocol::MakeSendHostKey(*hostKey));
    if (!keyReply)
    {
        return std::unexpected(keyReply.error());
    }
    if (!protocol::HasControllerKey(*keyReply))
    {
        return wrongAnswer("the controller gave an unknown key");
    }
    const auto answer = SendCommand(protocol::MakeSendChallenge(*challenge));
    if (!answer)
    {
        return std::unexpected(answer.error());
    }
    if (!protocol::HasAnswer(*answer, *expected))
    {
        return wrongAnswer("the controller did not confirm the key");
    }
    return SendCommand(protocol::MakeFinishPairing()).transform([](const auto& /*reply*/) {});
}

std::expected<void, BluetoothError> ControllerConnection::Impl::SendRumble(
    const protocol::RumbleReport& report)
{
    if (!rumbleCharacteristic)
    {
        const auto found =
            FindCharacteristic(kProControllerRumbleUuid, "finding the rumble characteristic");
        if (!found)
        {
            return std::unexpected(found.error());
        }
        rumbleCharacteristic = *found;
    }
    // Ignores the stop token, because a stop request must not prevent the vibration from ending.
    const auto sent = Await(rumbleCharacteristic.WriteValueAsync(
                                ToBuffer(report), gatt::GattWriteOption::WriteWithoutResponse),
                            kRumbleTimeout, "sending rumble");
    if (!sent)
    {
        return std::unexpected(sent.error());
    }
    return CheckStatus(*sent, "sending rumble");
}

void ControllerConnection::Impl::StopInput() noexcept
{
    if (!inputCharacteristic)
    {
        return;
    }
    try
    {
        {
            const std::scoped_lock lock(shared->callbackMutex);
            shared->callback = nullptr;
        }
        inputCharacteristic.ValueChanged(inputToken);
        if (!shared->link.WasDropped())
        {
            // Best effort: the controller also forgets this setting when the link closes.
            const auto written =
                Await(inputCharacteristic.WriteClientCharacteristicConfigurationDescriptorAsync(
                          gatt::GattClientCharacteristicConfigurationDescriptorValue::None),
                      2s, "turning off input notifications");
            static_cast<void>(written);
        }
    }
    catch (...)
    {
        // Nothing useful can be done: the connection is being torn down.
        inputCharacteristic = nullptr;
    }
    inputCharacteristic = nullptr;
}

void ControllerConnection::Impl::Close() noexcept
{
    StopInput();
    try
    {
        channel.reset();
        // Windows keeps the link open until every one of these has been closed.
        for (const auto& service : services)
        {
            service.Close();
        }
        services.clear();
        if (parameterRequest)
        {
            parameterRequest.Close();
        }
        if (session)
        {
            session.Close();
        }
        if (device)
        {
            device.ConnectionStatusChanged(statusToken);
            device.Close();
        }
    }
    catch (...)
    {
        // The objects are released next, which closes whatever is left.
        services.clear();
    }
}

ControllerConnection::ControllerConnection(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

ControllerConnection::~ControllerConnection()
{
    if (impl_)
    {
        impl_->Close();
    }
}

ControllerConnection::ControllerConnection(ControllerConnection&& other) noexcept = default;

ControllerConnection& ControllerConnection::operator=(ControllerConnection&& other) noexcept
{
    std::swap(impl_, other.impl_);
    return *this;
}

std::expected<ControllerConnection, BluetoothError> ControllerConnection::Open(
    const DiscoveredController& controller, std::stop_token stopToken)
{
    // Owned by a connection from the start, so that a failure part-way still closes everything.
    ControllerConnection connection(std::make_unique<Impl>());
    connection.impl_->stopToken = std::move(stopToken);
    try
    {
        if (const auto connected = connection.impl_->Connect(controller); !connected)
        {
            return std::unexpected(connected.error());
        }
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(ToError(error));
    }
    return connection;
}

std::expected<std::vector<GattServiceInfo>, BluetoothError> ControllerConnection::ListServices()
    const
{
    try
    {
        const ListingLimit limit(impl_->stopToken);
        std::vector<GattServiceInfo> result;
        for (const auto& service : impl_->services)
        {
            GattServiceInfo info{.uuid = FormatUuid(service.Uuid()),
                                 .handle = service.AttributeHandle(),
                                 .characteristics = {},
                                 .error = {}};
            auto characteristics = DescribeCharacteristics(service, limit);
            if (characteristics)
            {
                info.characteristics = std::move(*characteristics);
            }
            else
            {
                info.error = characteristics.error();
            }
            if (limit.Reached() && !info.error)
            {
                info.error = BluetoothError{.code = impl_->stopToken.stop_requested()
                                                        ? BluetoothErrorCode::Stopped
                                                        : BluetoothErrorCode::Timeout,
                                            .detail = "listing services"};
            }
            result.push_back(std::move(info));
        }
        return result;
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(ToError(error));
    }
}

std::expected<LinkParameters, BluetoothError> ControllerConnection::CurrentLinkParameters() const
{
    try
    {
        const auto parameters = impl_->device.GetConnectionParameters();
        // Windows reports the interval in units of 1.25 ms.
        return LinkParameters{.connectionInterval = 1250us * parameters.ConnectionInterval(),
                              .peripheralLatency = parameters.ConnectionLatency()};
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(ToError(error));
    }
}

bool ControllerConnection::FasterLinkAccepted() const
{
    return impl_->fasterLinkAccepted;
}

bool ControllerConnection::IsPairedInWindows() const
{
    try
    {
        return impl_->device.DeviceInformation().Pairing().IsPaired();
    }
    catch (const winrt::hresult_error&)
    {
        return false;
    }
}

bool ControllerConnection::WasDisconnected() const
{
    return impl_->shared->link.WasDropped();
}

std::expected<void, BluetoothError> ControllerConnection::StartInput(protocol::InputReportKind kind,
                                                                     InputCallback callback)
{
    try
    {
        return impl_->Subscribe(kind, std::move(callback));
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(ToError(error));
    }
}

std::expected<void, BluetoothError> ControllerConnection::EnableMotion()
{
    try
    {
        return impl_->EnableMotion();
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(ToError(error));
    }
}

std::expected<StickCalibrations, BluetoothError> ControllerConnection::ReadStickCalibration()
{
    try
    {
        return impl_->ReadStickCalibration();
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(ToError(error));
    }
}

std::expected<protocol::RotationOffset, BluetoothError> ControllerConnection::ReadRotationOffset()
{
    try
    {
        return impl_->ReadRotationOffset();
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(ToError(error));
    }
}

void ControllerConnection::StopInput() noexcept
{
    impl_->StopInput();
}

bool ControllerConnection::ReportRateAccepted() const
{
    return impl_->reportRateAccepted;
}

std::expected<protocol::ControllerData, BluetoothError> ControllerConnection::ReadControllerData()
{
    try
    {
        return impl_->ReadControllerData();
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(ToError(error));
    }
}

std::expected<void, BluetoothError> ControllerConnection::SetPlayerLights(std::uint8_t lights)
{
    try
    {
        return impl_->SendCommand(protocol::MakeSetPlayerLights(lights))
            .transform([](const auto& /*reply*/) {});
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(ToError(error));
    }
}

std::expected<std::vector<std::uint64_t>, BluetoothError> ControllerConnection::ReadPairedHosts()
{
    try
    {
        return impl_->ReadPairedHosts();
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(ToError(error));
    }
}

std::expected<void, BluetoothError> ControllerConnection::PairWith(std::uint64_t hostAddress)
{
    try
    {
        return impl_->PairWith(hostAddress);
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(ToError(error));
    }
}

std::expected<void, BluetoothError> ControllerConnection::SendRumble(
    const protocol::RumbleReport& report)
{
    try
    {
        return impl_->SendRumble(report);
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(ToError(error));
    }
}

} // namespace switch2::bluetooth
