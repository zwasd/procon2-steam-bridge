#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

namespace switch2::protocol
{

// Bluetooth company identifier used in the controllers' manufacturer data.
inline constexpr std::uint16_t kNintendoCompanyId = 0x0553;
// USB vendor identifier repeated inside that data.
inline constexpr std::uint16_t kNintendoVendorId = 0x057E;

enum class ControllerModel : std::uint8_t
{
    Unknown,
    JoyCon2Right,
    JoyCon2Left,
    ProController2,
    GameCubeController,
};

enum class AdvertisementKind : std::uint8_t
{
    Standard,     // No host address: the controller is discoverable.
    Reconnection, // Looking for a host it already knows.
    WakeConsole,  // Asking a known console to wake.
};

struct ControllerAdvertisement
{
    ControllerModel model{ControllerModel::Unknown};
    AdvertisementKind kind{AdvertisementKind::Standard};
    std::uint16_t productId{};
    // Address of the host the controller is looking for, most significant byte first.
    // This identifies someone's console or PC: do not log it by default.
    std::array<std::byte, 6> hostAddress{};
};

enum class AdvertisementError : std::uint8_t
{
    WrongCompany,
    Truncated,
    WrongVendor,
};

// Parses manufacturer-specific advertisement data. `payload` excludes the two-byte company
// identifier, which Bluetooth APIs report separately.
[[nodiscard]] std::expected<ControllerAdvertisement, AdvertisementError>
ParseControllerAdvertisement(std::uint16_t companyId, std::span<const std::byte> payload);

// The same address as a number, as Windows gives them. Zero if there is none.
[[nodiscard]] std::uint64_t HostAddressOf(const ControllerAdvertisement& advertisement);

[[nodiscard]] std::string_view ToString(ControllerModel model);
[[nodiscard]] std::string_view ToString(AdvertisementKind kind);
[[nodiscard]] std::string_view ToString(AdvertisementError error);

} // namespace switch2::protocol
