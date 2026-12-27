#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace switch2::emulation
{

inline constexpr std::uint16_t kVendorId = 0x057E;
inline constexpr std::uint16_t kProductId = 0x2069;
inline constexpr std::uint16_t kDeviceRevision = 0x0201;
inline constexpr std::uint8_t kInterfaceCount = 2;

inline constexpr std::uint8_t kHidInterface = 0;
inline constexpr std::uint8_t kCommandInterface = 1;

// Endpoint numbers. Each is used in both directions.
inline constexpr std::uint8_t kHidEndpoint = 1;
inline constexpr std::uint8_t kCommandEndpoint = 2;
inline constexpr std::size_t kPacketSize = 64;

// The request that Windows uses to ask for the Microsoft descriptors below.
inline constexpr std::uint8_t kMicrosoftVendorCode = 0x01;

[[nodiscard]] std::vector<std::byte> DeviceDescriptor();
[[nodiscard]] std::vector<std::byte> ConfigurationDescriptor();
[[nodiscard]] std::vector<std::byte> HidDescriptor();
[[nodiscard]] std::vector<std::byte> HidReportDescriptor();
// `number` tells controllers on the same PC apart by their serial numbers. The first is 1.
[[nodiscard]] std::optional<std::vector<std::byte>> StringDescriptor(std::uint8_t index,
                                                                     unsigned number = 1);

// These make Windows use its own WinUSB driver for the command interface.
[[nodiscard]] std::vector<std::byte> MicrosoftCompatibleIdDescriptor();
[[nodiscard]] std::vector<std::byte> MicrosoftPropertiesDescriptor();

} // namespace switch2::emulation
