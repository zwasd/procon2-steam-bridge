#include "switch2/bluetooth/connection.h"

#include "winrt_support.h"

#include <winrt/Windows.Devices.Bluetooth.GenericAttributeProfile.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.Streams.h>

#include <array>
#include <atomic>
#include <mutex>
#include <span>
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

constexpr auto kConnectTimeout = 20s;
constexpr auto kGattTimeout = 10s;

// Outlives the connection if a Windows callback is still running when it closes.
struct SharedState
{
    std::atomic<bool> disconnected{false};
    std::mutex callbackMutex;
    InputCallback callback;
};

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

std::expected<GattCharacteristicInfo, BluetoothError> DescribeCharacteristic(
    const gatt::GattCharacteristic& characteristic)
{
    GattCharacteristicInfo info{.uuid = FormatUuid(characteristic.Uuid()),
                                .handle = characteristic.AttributeHandle(),
                                .properties =
                                    DescribeProperties(characteristic.CharacteristicProperties()),
                                .descriptors = {}};
    const auto result = Await(characteristic.GetDescriptorsAsync(wdb::BluetoothCacheMode::Uncached),
                              kGattTimeout, "listing descriptors");
    if (!result)
    {
        return std::unexpected(result.error());
    }
    if (const auto status = CheckStatus(result->Status(), "listing descriptors"); !status)
    {
        return std::unexpected(status.error());
    }
    for (const auto& descriptor : result->Descriptors())
    {
        info.descriptors.push_back(
            {.uuid = FormatUuid(descriptor.Uuid()), .handle = descriptor.AttributeHandle()});
    }
    return info;
}

std::expected<std::vector<GattCharacteristicInfo>, BluetoothError> DescribeCharacteristics(
    const gatt::GattDeviceService& service)
{
    const auto result = Await(service.GetCharacteristicsAsync(wdb::BluetoothCacheMode::Uncached),
                              kGattTimeout, "listing characteristics");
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
        auto info = DescribeCharacteristic(characteristic);
        if (!info)
        {
            return std::unexpected(info.error());
        }
        characteristics.push_back(std::move(*info));
    }
    return characteristics;
}

} // namespace

struct ControllerConnection::Impl
{
    wdb::BluetoothLEDevice device{nullptr};
    gatt::GattSession session{nullptr};
    // Windows drops the faster connection setting if this object is released.
    wdb::BluetoothLEPreferredConnectionParametersRequest parameterRequest{nullptr};
    std::vector<gatt::GattDeviceService> services;
    gatt::GattCharacteristic inputCharacteristic{nullptr};
    winrt::event_token inputToken{};
    winrt::event_token statusToken{};
    std::shared_ptr<SharedState> shared = std::make_shared<SharedState>();

    std::expected<void, BluetoothError> Connect(const DiscoveredController& controller);
    std::expected<gatt::GattCharacteristic, BluetoothError> FindInput(InputReportKind kind) const;
    std::expected<void, BluetoothError> Subscribe(InputReportKind kind, InputCallback callback);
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
              kConnectTimeout, "finding the controller");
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
            if (sender.ConnectionStatus() == wdb::BluetoothConnectionStatus::Disconnected)
            {
                state->disconnected = true;
            }
        });

    const auto opened = Await(gatt::GattSession::FromDeviceIdAsync(device.BluetoothDeviceId()),
                              kConnectTimeout, "opening the GATT session");
    if (!opened)
    {
        return std::unexpected(opened.error());
    }
    session = *opened;
    session.MaintainConnection(true);

    // Listing services is what makes Windows establish the link.
    const auto result = Await(device.GetGattServicesAsync(wdb::BluetoothCacheMode::Uncached),
                              kConnectTimeout, "connecting to the controller");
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
    parameterRequest = device.RequestPreferredConnectionParameters(
        wdb::BluetoothLEPreferredConnectionParameters::ThroughputOptimized());
    return {};
}

std::expected<gatt::GattCharacteristic, BluetoothError> ControllerConnection::Impl::FindInput(
    InputReportKind kind) const
{
    const winrt::guid wanted =
        kind == InputReportKind::ProController ? kProControllerInputUuid : kCommonInputUuid;
    for (const auto& service : services)
    {
        if (service.Uuid() != kInputServiceUuid)
        {
            continue;
        }
        const auto result =
            Await(service.GetCharacteristicsForUuidAsync(wanted, wdb::BluetoothCacheMode::Uncached),
                  kGattTimeout, "finding the input characteristic");
        if (!result)
        {
            return std::unexpected(result.error());
        }
        if (const auto status = CheckStatus(result->Status(), "finding the input characteristic");
            !status)
        {
            return std::unexpected(status.error());
        }
        if (result->Characteristics().Size() > 0)
        {
            return result->Characteristics().GetAt(0);
        }
    }
    return std::unexpected(BluetoothError{.code = BluetoothErrorCode::NotFound,
                                          .detail = "this controller does not offer that report"});
}

std::expected<void, BluetoothError> ControllerConnection::Impl::Subscribe(InputReportKind kind,
                                                                          InputCallback callback)
{
    StopInput();
    const auto characteristic = FindInput(kind);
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
            const auto receivedAt = std::chrono::steady_clock::now();
            const auto buffer = arguments.CharacteristicValue();
            const auto bytes = std::as_bytes(std::span(buffer.data(), buffer.Length()));
            const std::scoped_lock lock(state->callbackMutex);
            if (state->callback)
            {
                state->callback({.receivedAt = receivedAt, .data = {bytes.begin(), bytes.end()}});
            }
        });

    const auto written =
        Await(inputCharacteristic.WriteClientCharacteristicConfigurationDescriptorAsync(
                  gatt::GattClientCharacteristicConfigurationDescriptorValue::Notify),
              kGattTimeout, "turning on input notifications");
    if (!written)
    {
        return std::unexpected(written.error());
    }
    return CheckStatus(*written, "turning on input notifications");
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
        if (!shared->disconnected)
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
        shared->disconnected = true;
    }
    inputCharacteristic = nullptr;
}

void ControllerConnection::Impl::Close() noexcept
{
    StopInput();
    try
    {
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
        shared->disconnected = true;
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
    const DiscoveredController& controller)
{
    // Owned by a connection from the start, so that a failure part-way still closes everything.
    ControllerConnection connection(std::make_unique<Impl>());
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
        std::vector<GattServiceInfo> result;
        for (const auto& service : impl_->services)
        {
            GattServiceInfo info{.uuid = FormatUuid(service.Uuid()),
                                 .handle = service.AttributeHandle(),
                                 .characteristics = {},
                                 .error = {}};
            auto characteristics = DescribeCharacteristics(service);
            if (characteristics)
            {
                info.characteristics = std::move(*characteristics);
            }
            else
            {
                info.error = characteristics.error();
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
    return impl_->shared->disconnected;
}

std::expected<void, BluetoothError> ControllerConnection::StartInput(InputReportKind kind,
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

void ControllerConnection::StopInput() noexcept
{
    impl_->StopInput();
}

} // namespace switch2::bluetooth
