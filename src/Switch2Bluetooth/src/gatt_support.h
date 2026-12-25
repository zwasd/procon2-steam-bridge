#pragma once

#include "winrt_support.h"

#include <winrt/Windows.Devices.Bluetooth.GenericAttributeProfile.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <chrono>
#include <concepts>
#include <cstddef>
#include <expected>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>

namespace switch2::bluetooth
{

namespace wdb = winrt::Windows::Devices::Bluetooth;
namespace gatt = winrt::Windows::Devices::Bluetooth::GenericAttributeProfile;

inline constexpr std::chrono::seconds kGattTimeout{10};

[[nodiscard]] winrt::Windows::Storage::Streams::Buffer ToBuffer(std::span<const std::byte> bytes);

[[nodiscard]] std::expected<void, BluetoothError> CheckStatus(gatt::GattCommunicationStatus status,
                                                              std::string_view what);

// Turns the result of a GATT operation into an error, unless both Windows and the controller say
// that it succeeded.
template <typename Result>
std::expected<Result, BluetoothError> CheckResult(std::expected<Result, BluetoothError> result,
                                                  std::string_view what)
{
    if (!result)
    {
        return result;
    }
    const auto status = [&] {
        if constexpr (std::same_as<Result, gatt::GattCommunicationStatus>)
        {
            return *result;
        }
        else
        {
            return result->Status();
        }
    }();
    if (const auto checked = CheckStatus(status, what); !checked)
    {
        return std::unexpected(checked.error());
    }
    return result;
}

// Await for a GATT operation, which can also fail with a status of its own.
template <typename Operation>
auto AwaitGatt(const Operation& operation, std::chrono::milliseconds timeout,
               const std::string& what, const std::stop_token& stopToken = {})
{
    return CheckResult(Await(operation, timeout, what, stopToken), what);
}

// Asks the controller to send a notification whenever this value changes.
[[nodiscard]] std::expected<void, BluetoothError> TurnOnNotifications(
    const gatt::GattCharacteristic& characteristic, const std::string& what,
    const std::stop_token& stopToken);

} // namespace switch2::bluetooth
