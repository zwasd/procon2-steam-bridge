#include "switch2/bluetooth/types.h"

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

namespace switch2::bluetooth
{

std::string FormatAddress(std::uint64_t address, AddressDisplay display)
{
    const auto byteAt = [address](unsigned index) { return (address >> (index * 8U)) & 0xFFU; };
    if (display == AddressDisplay::Redacted)
    {
        return std::format("**:**:**:**:**:{:02X}", byteAt(0));
    }
    return std::format("{:02X}:{:02X}:{:02X}:{:02X}:{:02X}:{:02X}", byteAt(5), byteAt(4), byteAt(3),
                       byteAt(2), byteAt(1), byteAt(0));
}

std::string_view ToString(BluetoothErrorCode code)
{
    switch (code)
    {
    case BluetoothErrorCode::AdapterUnavailable:
        return "Bluetooth is unavailable";
    case BluetoothErrorCode::TurnedOff:
        return "Bluetooth is turned off";
    case BluetoothErrorCode::DeviceUnreachable:
        return "controller is unreachable";
    case BluetoothErrorCode::Timeout:
        return "operation timed out";
    case BluetoothErrorCode::AccessDenied:
        return "access denied";
    case BluetoothErrorCode::NotFound:
        return "not found";
    case BluetoothErrorCode::ProtocolError:
        return "GATT protocol error";
    case BluetoothErrorCode::CommandRejected:
        return "command rejected";
    case BluetoothErrorCode::Stopped:
        return "stopped";
    case BluetoothErrorCode::SystemError:
        return "Windows error";
    }
    return "unknown error";
}

} // namespace switch2::bluetooth
