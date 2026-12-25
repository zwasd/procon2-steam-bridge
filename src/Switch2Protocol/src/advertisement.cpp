#include "switch2/protocol/advertisement.h"

#include "byte_reader.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

namespace switch2::protocol
{
namespace
{

// Offsets within the payload, after the company identifier. Published by
// github.com/ndeadly/switch2_controller_research; not yet confirmed on our hardware.
constexpr std::size_t kVendorIdOffset = 3;
constexpr std::size_t kProductIdOffset = 5;
constexpr std::size_t kStateOffset = 9;
constexpr std::size_t kHostAddressOffset = 10;
constexpr std::size_t kHostAddressSize = 6;
constexpr std::size_t kMinimumPayloadSize = kHostAddressOffset + kHostAddressSize;

constexpr std::byte kWakeState{0x81};

ControllerModel ModelFromProductId(std::uint16_t productId)
{
    switch (productId)
    {
    case 0x2066:
        return ControllerModel::JoyCon2Right;
    case 0x2067:
        return ControllerModel::JoyCon2Left;
    case 0x2069:
        return ControllerModel::ProController2;
    case 0x2073:
        return ControllerModel::GameCubeController;
    default:
        return ControllerModel::Unknown;
    }
}

} // namespace

std::expected<ControllerAdvertisement, AdvertisementError> ParseControllerAdvertisement(
    std::uint16_t companyId, std::span<const std::byte> payload)
{
    if (companyId != kNintendoCompanyId)
    {
        return std::unexpected(AdvertisementError::WrongCompany);
    }
    if (payload.size() < kMinimumPayloadSize)
    {
        return std::unexpected(AdvertisementError::Truncated);
    }
    if (ReadUint16LittleEndian(payload, kVendorIdOffset) != kNintendoVendorId)
    {
        return std::unexpected(AdvertisementError::WrongVendor);
    }

    ControllerAdvertisement result;
    result.productId = ReadUint16LittleEndian(payload, kProductIdOffset);
    result.model = ModelFromProductId(result.productId);

    const auto address = payload.subspan(kHostAddressOffset, kHostAddressSize);
    std::ranges::reverse_copy(address, result.hostAddress.begin());

    if (payload[kStateOffset] == kWakeState)
    {
        result.kind = AdvertisementKind::WakeConsole;
    }
    else if (std::ranges::any_of(address, [](std::byte value) { return value != std::byte{0}; }))
    {
        result.kind = AdvertisementKind::Reconnection;
    }
    return result;
}

std::uint64_t HostAddressOf(const ControllerAdvertisement& advertisement)
{
    std::uint64_t address = 0;
    for (const std::byte value : advertisement.hostAddress)
    {
        address = (address << 8U) | std::to_integer<std::uint64_t>(value);
    }
    return address;
}

std::string_view ToString(ControllerModel model)
{
    switch (model)
    {
    case ControllerModel::JoyCon2Right:
        return "Joy-Con 2 (R)";
    case ControllerModel::JoyCon2Left:
        return "Joy-Con 2 (L)";
    case ControllerModel::ProController2:
        return "Switch 2 Pro Controller";
    case ControllerModel::GameCubeController:
        return "GameCube Controller (Switch 2)";
    case ControllerModel::Unknown:
        break;
    }
    return "Unknown Nintendo controller";
}

std::string_view ToString(AdvertisementKind kind)
{
    switch (kind)
    {
    case AdvertisementKind::Standard:
        return "discoverable";
    case AdvertisementKind::Reconnection:
        return "looking for a known host";
    case AdvertisementKind::WakeConsole:
        return "waking a known console";
    }
    return "unknown";
}

std::string_view ToString(AdvertisementError error)
{
    switch (error)
    {
    case AdvertisementError::WrongCompany:
        return "not Nintendo manufacturer data";
    case AdvertisementError::Truncated:
        return "manufacturer data is too short";
    case AdvertisementError::WrongVendor:
        return "unexpected vendor ID";
    }
    return "unknown error";
}

} // namespace switch2::protocol
