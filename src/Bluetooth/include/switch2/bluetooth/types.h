#pragma once

#include "switch2/protocol/advertisement.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace switch2::bluetooth
{

enum class BluetoothErrorCode : std::uint8_t
{
    AdapterUnavailable,
    TurnedOff, // By the user, in Windows.
    DeviceUnreachable,
    Timeout,
    AccessDenied,
    NotFound,
    ProtocolError,
    CommandRejected,
    Stopped,
    SystemError,
};

struct BluetoothError
{
    BluetoothErrorCode code{BluetoothErrorCode::SystemError};
    std::string detail;
};

struct DiscoveredController
{
    std::uint64_t address{};
    bool isRandomAddress{};
    std::int16_t signalStrengthDbm{};
    protocol::ControllerAdvertisement advertisement;
};

enum class AddressDisplay : std::uint8_t
{
    Redacted, // Only the last byte, enough to tell two controllers apart.
    Full,
};

[[nodiscard]] std::string FormatAddress(std::uint64_t address, AddressDisplay display);
[[nodiscard]] std::string_view ToString(BluetoothErrorCode code);

} // namespace switch2::bluetooth
