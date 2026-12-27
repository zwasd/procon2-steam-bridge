#include "switch2/bluetooth/connection.h"

#include "command_channel.h"
#include "gatt_listing.h"
#include "gatt_support.h"
#include "winrt_support.h"

#include "switch2/bluetooth/controller_commands.h"
#include "switch2/bluetooth/gatt_info.h"
#include "switch2/bluetooth/link_monitor.h"
#include "switch2/bluetooth/types.h"
#include "switch2/protocol/headset_audio.h"
#include "switch2/protocol/input_report.h"
#include "switch2/protocol/rumble.h"

#include <winrt/Windows.Devices.Enumeration.h>

#include <array>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

namespace switch2::bluetooth
{
namespace
{

using namespace std::chrono_literals;

// Published by github.com/ndeadly/switch2_controller_research.
constexpr winrt::guid kInputServiceUuid{"ab7de9be-89fe-49ad-828f-118f09df7fd0"};
constexpr winrt::guid kCommonInputUuid{"ab7de9be-89fe-49ad-828f-118f09df7fd2"};
constexpr winrt::guid kProControllerInputUuid{"7492866c-ec3e-4619-8258-32755ffcc0f8"};
constexpr winrt::guid kCommandUuid{"649d4ac9-8eb7-4e6c-af44-1ea54fe5f005"};
constexpr winrt::guid kCommandReplyUuid{"c765a961-d9d8-4d36-a20a-5315b111836a"};

constexpr winrt::guid kProControllerRumbleUuid{"cc483f51-9258-427d-a939-630c31f72b05"};
constexpr winrt::guid kHeadsetOutputUuid{"cc483f51-9258-427d-a939-630c31f72b06"};
// Published by github.com/Akkeoss/Pad2Link, from a recording of what the console writes.
constexpr winrt::guid kReportRateUuid{"679d5510-5a24-4dee-9557-95df80486ecb"};
constexpr std::array kFullReportRate{std::byte{0x85}, std::byte{0x00}};

constexpr auto kConnectTimeout = 20s;
constexpr auto kRumbleTimeout = 500ms;
constexpr auto kFinalCommandTimeout = 1s; // For sending, and again for the reply.
constexpr auto kProReportTimeout = 500ms;
// 160 ms of sound. If more is waiting, the link is too slow.
constexpr std::size_t kMaximumWaitingSounds = 16;
// Every write also has three bytes of its own.
constexpr std::size_t kSoundPduSize = protocol::kHeadsetWriteSize + 3;

// Outlives the connection if a Windows callback is still running when it closes.
struct SharedState
{
    LinkMonitor link;
    std::mutex callbackMutex;
    InputCallback callback;
};

// Waits for one notification. Shared with a callback that may still run afterwards.
struct FirstReport
{
    std::mutex mutex;
    std::condition_variable arrived;
    std::vector<std::byte> data;

    bool Wait()
    {
        std::unique_lock lock(mutex);
        return arrived.wait_for(lock, kProReportTimeout, [this] { return !data.empty(); });
    }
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
    gatt::GattCharacteristic powerCharacteristic{nullptr};
    gatt::GattCharacteristic soundCharacteristic{nullptr};
    std::deque<winrt::Windows::Foundation::IAsyncOperation<gatt::GattCommunicationStatus>> sounds;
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
    std::expected<std::vector<std::byte>, BluetoothError> SendCommand(
        std::span<const std::byte> command, const CommandLimits& limits);
    [[nodiscard]] bool RequestReportRate(const gatt::GattCharacteristic& characteristic) const;
    std::expected<void, BluetoothError> SendRumble(const protocol::RumbleReport& report);
    std::expected<std::vector<std::byte>, BluetoothError> ReceiveProReport();
    std::expected<void, BluetoothError> PrepareSound();
    std::expected<void, BluetoothError> CheckSentSounds();
    std::expected<void, BluetoothError> SendSound(const protocol::HeadsetWrite& half);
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
    const auto result = AwaitGatt(device.GetGattServicesAsync(wdb::BluetoothCacheMode::Uncached),
                                  kConnectTimeout, "connecting to the controller", stopToken);
    if (!result)
    {
        return std::unexpected(result.error());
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
        const auto result = AwaitGatt(
            service.GetCharacteristicsForUuidAsync(wanted, wdb::BluetoothCacheMode::Uncached),
            kGattTimeout, what, stopToken);
        if (!result)
        {
            return std::unexpected(result.error());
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
bool ControllerConnection::Impl::RequestReportRate(
    const gatt::GattCharacteristic& characteristic) const
{
    try
    {
        const auto found = AwaitGatt(characteristic.GetDescriptorsForUuidAsync(
                                         kReportRateUuid, wdb::BluetoothCacheMode::Uncached),
                                     kGattTimeout, "finding the report rate", stopToken);
        if (!found || found->Descriptors().Size() == 0)
        {
            return false;
        }
        const auto written =
            AwaitGatt(found->Descriptors().GetAt(0).WriteValueAsync(ToBuffer(kFullReportRate)),
                      kGattTimeout, "setting the report rate", stopToken);
        return written.has_value();
    }
    catch (const winrt::hresult_error&)
    {
        return false;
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
        reportRateAccepted = RequestReportRate(inputCharacteristic);
    }
    return TurnOnNotifications(inputCharacteristic, "turning on input notifications", stopToken);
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
    auto opened = CommandChannel::Open(*commands, *replies, stopToken);
    if (!opened)
    {
        return std::unexpected(opened.error());
    }
    return &channel.emplace(std::move(*opened));
}

std::expected<std::vector<std::byte>, BluetoothError> ControllerConnection::Impl::SendCommand(
    std::span<const std::byte> command, const CommandLimits& limits)
{
    const auto opened = OpenCommandChannel();
    if (!opened)
    {
        return std::unexpected(opened.error());
    }
    auto reply = (*opened)->Send(command, limits);
    if (!reply && reply.error().code == BluetoothErrorCode::Timeout && shared->link.WasDropped())
    {
        // Other commands would only time out as well.
        reply.error().code = BluetoothErrorCode::DeviceUnreachable;
    }
    return reply;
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
    return AwaitGatt(rumbleCharacteristic.WriteValueAsync(
                         ToBuffer(report), gatt::GattWriteOption::WriteWithoutResponse),
                     kRumbleTimeout, "sending rumble")
        .transform([](auto /*status*/) {});
}

std::expected<std::vector<std::byte>, BluetoothError> ControllerConnection::Impl::ReceiveProReport()
{
    if (inputCharacteristic && inputCharacteristic.Uuid() == kProControllerInputUuid)
    {
        return std::unexpected(BluetoothError{.code = BluetoothErrorCode::ProtocolError,
                                              .detail = "this report is already in use"});
    }
    if (!powerCharacteristic)
    {
        const auto found =
            FindCharacteristic(kProControllerInputUuid, "finding the battery characteristic");
        if (!found)
        {
            return std::unexpected(found.error());
        }
        powerCharacteristic = *found;
    }
    const auto first = std::make_shared<FirstReport>();
    // Also stops listening if Windows throws an error below.
    auto handler = powerCharacteristic.ValueChanged(
        winrt::auto_revoke,
        [first](const auto& /*sender*/, const gatt::GattValueChangedEventArgs& arguments) {
            const auto buffer = arguments.CharacteristicValue();
            const auto bytes = ToBytes(buffer);
            const std::scoped_lock lock(first->mutex);
            if (first->data.empty())
            {
                first->data.assign(bytes.begin(), bytes.end());
                first->arrived.notify_all();
            }
        });
    const auto started =
        TurnOnNotifications(powerCharacteristic, "turning on the battery report", stopToken);
    // It may only start once its rate is set, as the console does.
    const bool arrived =
        started && (first->Wait() || (RequestReportRate(powerCharacteristic) && first->Wait()));
    handler.revoke();
    const auto stopped =
        AwaitGatt(powerCharacteristic.WriteClientCharacteristicConfigurationDescriptorAsync(
                      gatt::GattClientCharacteristicConfigurationDescriptorValue::None),
                  kGattTimeout, "turning off the battery report", stopToken);
    if (!started)
    {
        return std::unexpected(started.error());
    }
    if (!stopped)
    {
        return std::unexpected(stopped.error());
    }
    if (!arrived)
    {
        return std::unexpected(BluetoothError{.code = BluetoothErrorCode::Timeout,
                                              .detail = "no battery report arrived"});
    }
    const std::scoped_lock lock(first->mutex);
    return first->data;
}

std::expected<void, BluetoothError> ControllerConnection::Impl::PrepareSound()
{
    if (soundCharacteristic)
    {
        return {};
    }
    if (session.MaxPduSize() < kSoundPduSize)
    {
        return std::unexpected(
            BluetoothError{.code = BluetoothErrorCode::ProtocolError,
                           .detail = "the link does not allow packets as long as sound needs"});
    }
    const auto found = FindCharacteristic(kHeadsetOutputUuid, "finding the headphone jack");
    if (!found)
    {
        return std::unexpected(found.error());
    }
    soundCharacteristic = *found;
    return {};
}

// Forgets the writes that Windows has finished. The error is the first one that failed.
std::expected<void, BluetoothError> ControllerConnection::Impl::CheckSentSounds()
{
    using winrt::Windows::Foundation::AsyncStatus;
    while (!sounds.empty() && sounds.front().Status() != AsyncStatus::Started)
    {
        const auto finished = sounds.front();
        sounds.pop_front();
        if (const auto checked = CheckStatus(finished.GetResults(), "sending sound"); !checked)
        {
            return checked;
        }
    }
    return {};
}

std::expected<void, BluetoothError> ControllerConnection::Impl::SendSound(
    const protocol::HeadsetWrite& half)
{
    if (const auto prepared = PrepareSound(); !prepared)
    {
        return prepared;
    }
    if (const auto checked = CheckSentSounds(); !checked)
    {
        return checked;
    }
    if (sounds.size() >= kMaximumWaitingSounds)
    {
        return std::unexpected(BluetoothError{.code = BluetoothErrorCode::Timeout,
                                              .detail = "the link is too slow for sound"});
    }
    sounds.push_back(soundCharacteristic.WriteValueAsync(
        ToBuffer(half), gatt::GattWriteOption::WriteWithoutResponse));
    return {};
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
    if (const auto connected = CatchErrors([&] { return connection.impl_->Connect(controller); });
        !connected)
    {
        return std::unexpected(connected.error());
    }
    return connection;
}

std::expected<std::vector<GattServiceInfo>, BluetoothError> ControllerConnection::ListServices()
    const
{
    return CatchErrors([&]() -> std::expected<std::vector<GattServiceInfo>, BluetoothError> {
        return DescribeServices(impl_->services, impl_->stopToken);
    });
}

std::expected<LinkParameters, BluetoothError> ControllerConnection::CurrentLinkParameters() const
{
    return CatchErrors([&]() -> std::expected<LinkParameters, BluetoothError> {
        const auto parameters = impl_->device.GetConnectionParameters();
        // Windows reports the interval in units of 1.25 ms.
        return LinkParameters{.connectionInterval = 1250us * parameters.ConnectionInterval(),
                              .peripheralLatency = parameters.ConnectionLatency()};
    });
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
    return CatchErrors([&] { return impl_->Subscribe(kind, std::move(callback)); });
}

ControllerCommands ControllerConnection::Commands()
{
    return ControllerCommands([impl = impl_.get()](std::span<const std::byte> command) {
        return CatchErrors(
            [&] { return impl->SendCommand(command, {.stopToken = impl->stopToken}); });
    });
}

ControllerCommands ControllerConnection::FinalCommands()
{
    return ControllerCommands([impl = impl_.get()](std::span<const std::byte> command) {
        return CatchErrors([&] {
            return impl->SendCommand(
                command, {.sending = kFinalCommandTimeout, .reply = kFinalCommandTimeout});
        });
    });
}

void ControllerConnection::StopInput() noexcept
{
    impl_->StopInput();
}

bool ControllerConnection::ReportRateAccepted() const
{
    return impl_->reportRateAccepted;
}

std::expected<void, BluetoothError> ControllerConnection::SendRumble(
    const protocol::RumbleReport& report)
{
    return CatchErrors([&] { return impl_->SendRumble(report); });
}

std::expected<std::vector<std::byte>, BluetoothError> ControllerConnection::ReceiveProReport()
{
    return CatchErrors([&] { return impl_->ReceiveProReport(); });
}

std::expected<void, BluetoothError> ControllerConnection::PrepareSound()
{
    return CatchErrors([&] { return impl_->PrepareSound(); });
}

std::expected<void, BluetoothError> ControllerConnection::SendSound(
    const protocol::HeadsetWrite& half)
{
    return CatchErrors([&] { return impl_->SendSound(half); });
}

std::expected<std::size_t, BluetoothError> ControllerConnection::WaitingSounds()
{
    return CatchErrors([&] {
        return impl_->CheckSentSounds().transform([this] { return impl_->sounds.size(); });
    });
}

} // namespace switch2::bluetooth
