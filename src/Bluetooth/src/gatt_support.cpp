#include "gatt_support.h"

#include "switch2/bluetooth/types.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>

namespace switch2::bluetooth
{

winrt::Windows::Storage::Streams::Buffer ToBuffer(std::span<const std::byte> bytes)
{
    winrt::Windows::Storage::Streams::Buffer buffer(static_cast<std::uint32_t>(bytes.size()));
    buffer.Length(buffer.Capacity());
    std::ranges::copy(bytes,
                      std::as_writable_bytes(std::span(buffer.data(), buffer.Length())).begin());
    return buffer;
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

std::expected<void, BluetoothError> TurnOnNotifications(
    const gatt::GattCharacteristic& characteristic, const std::string& what,
    const std::stop_token& stopToken)
{
    return AwaitGatt(characteristic.WriteClientCharacteristicConfigurationDescriptorAsync(
                         gatt::GattClientCharacteristicConfigurationDescriptorValue::Notify),
                     kGattTimeout, what, stopToken)
        .transform([](auto /*status*/) {});
}

} // namespace switch2::bluetooth
