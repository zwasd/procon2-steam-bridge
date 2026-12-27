#include "switch2/common/selection.h"

#include "switch2/bluetooth/scanner.h"
#include "switch2/bluetooth/types.h"
#include "switch2/protocol/advertisement.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace switch2::common
{
namespace
{

using bluetooth::DiscoveredController;

constexpr std::size_t kFullAddressLength = 17;

std::optional<std::uint64_t> ParseByte(std::string_view text)
{
    std::uint64_t value = 0;
    const char* const end = std::to_address(text.end());
    const auto [stopped, error] = std::from_chars(std::to_address(text.begin()), end, value, 16);
    if (text.size() != 2 || error != std::errc{} || stopped != end)
    {
        return std::nullopt;
    }
    return value;
}

bool Matches(const DiscoveredController& controller, const DeviceSelector& selector)
{
    const std::uint64_t address =
        selector.lastByteOnly ? controller.address & 0xFFU : controller.address;
    return address == selector.address;
}

bool IsAvailable(const protocol::ControllerAdvertisement& advertisement, std::uint64_t ownAddress)
{
    return advertisement.kind == protocol::AdvertisementKind::Standard ||
           (ownAddress != 0 && protocol::HostAddressOf(advertisement) == ownAddress);
}

} // namespace

std::expected<DeviceSelector, std::string> ParseDeviceSelector(std::string_view text)
{
    const auto invalid = std::unexpected(
        std::string("--device needs the last two characters of an address, or a full address"));
    if (text.size() == 2)
    {
        const auto value = ParseByte(text);
        if (!value)
        {
            return invalid;
        }
        return DeviceSelector{.address = *value, .lastByteOnly = true};
    }
    if (text.size() != kFullAddressLength)
    {
        return invalid;
    }
    std::uint64_t address = 0;
    for (std::size_t i = 0; i < text.size(); i += 3)
    {
        const auto value = ParseByte(text.substr(i, 2));
        if (!value || (i > 0 && text[i - 1] != ':'))
        {
            return invalid;
        }
        address = (address << 8U) | *value;
    }
    return DeviceSelector{.address = address, .lastByteOnly = false};
}

bool IsReadyToConnect(const DiscoveredController& controller,
                      const std::optional<DeviceSelector>& selector, std::uint64_t ownAddress)
{
    return IsAvailable(controller.advertisement, ownAddress) &&
           (!selector || Matches(controller, *selector));
}

bool IsProControllerReady(const DiscoveredController& controller,
                          const std::optional<DeviceSelector>& selector, std::uint64_t ownAddress)
{
    return controller.advertisement.model == protocol::ControllerModel::ProController2 &&
           IsReadyToConnect(controller, selector, ownAddress);
}

bluetooth::ScanOptions ScanUntilReady(ReadyCheck isReady,
                                      const std::optional<DeviceSelector>& selector,
                                      std::uint64_t ownAddress)
{
    using namespace std::chrono_literals;
    return {.duration = 30s,
            .onAdvertisement =
                [isReady, selector, ownAddress](const DiscoveredController& controller) {
                    return isReady(controller, selector, ownAddress);
                },
            // With no device named, check that there is only one to choose from.
            .settleTime = selector ? 0ms : 1000ms};
}

std::expected<DiscoveredController, std::string> ChooseController(
    std::span<const DiscoveredController> found, const std::optional<DeviceSelector>& selector,
    std::uint64_t ownAddress)
{
    if (found.empty())
    {
        return std::unexpected(
            "no controller found; hold its sync button until the lights sweep, then try again");
    }
    if (!selector)
    {
        if (found.size() > 1)
        {
            return std::unexpected("several controllers found; choose one with --device");
        }
        if (!IsAvailable(found.front().advertisement, ownAddress))
        {
            return std::unexpected(
                "the controller found is looking for another host and may not be "
                "yours; hold the sync button, or choose it with --device");
        }
        return found.front();
    }

    std::vector<DiscoveredController> matching;
    std::ranges::copy_if(found, std::back_inserter(matching),
                         [&](const auto& controller) { return Matches(controller, *selector); });
    if (matching.empty())
    {
        return std::unexpected("no controller matches --device");
    }
    if (matching.size() > 1)
    {
        return std::unexpected("several controllers match --device; use the full address, which "
                               "'scan --show-addresses' prints");
    }
    return matching.front();
}

} // namespace switch2::common
