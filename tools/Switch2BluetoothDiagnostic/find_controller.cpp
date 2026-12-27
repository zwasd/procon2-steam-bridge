#include "find_controller.h"

#include "options.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/bluetooth/scanner.h"
#include "switch2/bluetooth/types.h"
#include "switch2/common/console.h"
#include "switch2/common/errors.h"
#include "switch2/common/selection.h"
#include "switch2/protocol/advertisement.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <map>
#include <memory>
#include <print>
#include <ratio>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace switch2::diagnostic
{
namespace
{

using bluetooth::ControllerConnection;
using bluetooth::DiscoveredController;
using common::Describe;
using common::StopRequested;
using common::StopSource;

// Prints a line whenever a controller appears or changes state, because pairing mode can be brief.
class StatePrinter
{
  public:
    explicit StatePrinter(bluetooth::AddressDisplay display) : display_(display) {}

    void Update(const DiscoveredController& controller)
    {
        const auto kind = controller.advertisement.kind;
        const auto [entry, isNew] = kinds_.try_emplace(controller.address, kind);
        if (!isNew && std::exchange(entry->second, kind) == kind)
        {
            return;
        }
        const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start_;
        std::println("  {:5.1f} s  {}  {}", elapsed.count(),
                     bluetooth::FormatAddress(controller.address, display_),
                     protocol::ToString(kind));
    }

  private:
    bluetooth::AddressDisplay display_;
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
    std::map<std::uint64_t, protocol::AdvertisementKind> kinds_;
};

void PrintController(const DiscoveredController& controller, const Options& options)
{
    std::println("  {}  {} [product {:04X}], {} dBm, {}",
                 bluetooth::FormatAddress(controller.address, AddressDisplayFor(options)),
                 protocol::ToString(controller.advertisement.model),
                 controller.advertisement.productId, controller.signalStrengthDbm,
                 protocol::ToString(controller.advertisement.kind));
}

} // namespace

std::string FormatBytes(std::span<const std::byte> bytes)
{
    std::string text;
    for (const std::byte value : bytes)
    {
        text += std::format(" {:02x}", std::to_integer<unsigned>(value));
    }
    return text;
}

bluetooth::AddressDisplay AddressDisplayFor(const Options& options)
{
    return options.showAddresses ? bluetooth::AddressDisplay::Full
                                 : bluetooth::AddressDisplay::Redacted;
}

std::expected<std::vector<DiscoveredController>, std::string> FindControllers(
    bluetooth::ScanOptions scan, const Options& options)
{
    scan.onAdvertisement =
        [printer = std::make_shared<StatePrinter>(AddressDisplayFor(options)),
         isReady = std::move(scan.onAdvertisement)](const DiscoveredController& controller) {
            printer->Update(controller);
            return isReady && isReady(controller);
        };
    auto result = bluetooth::ScanForControllers(std::move(scan), StopSource().get_token());
    if (!result)
    {
        return std::unexpected(Describe(result.error()));
    }
    std::println("Found {} controller(s).", result->controllers.size());
    for (const auto& controller : result->controllers)
    {
        PrintController(controller, options);
    }
    if (result->truncated)
    {
        std::println("Warning: more were seen than can be listed. Something nearby may be sending "
                     "fake advertisements.");
    }
    return std::move(result->controllers);
}

std::expected<ControllerConnection, std::string> ConnectToController(const Options& options)
{
    // Only a paired controller looks for this address, so without it pairing mode still works.
    const std::uint64_t ownAddress = bluetooth::AdapterAddress().value_or(0);
    auto scan = common::ScanUntilReady(common::IsReadyToConnect, options.device, ownAddress);
    std::println("Hold the controller's sync button until the lights sweep. If it is paired with "
                 "this PC, press any button instead. Waiting up to {}...",
                 std::chrono::duration_cast<std::chrono::seconds>(scan.duration));
    const auto found = FindControllers(std::move(scan), options);
    if (!found)
    {
        return std::unexpected(found.error());
    }
    if (StopRequested())
    {
        return std::unexpected("stopped");
    }
    const auto chosen = common::ChooseController(*found, options.device, ownAddress);
    if (!chosen)
    {
        return std::unexpected(chosen.error());
    }

    if (!common::IsReadyToConnect(*chosen, options.device, ownAddress))
    {
        std::println("Warning: this controller is not in pairing mode, so it may not answer.");
    }
    std::println("Connecting...");
    auto connection = ControllerConnection::Open(*chosen, StopSource().get_token());
    if (!connection)
    {
        return std::unexpected(Describe(connection.error()));
    }
    if (connection->IsPairedInWindows())
    {
        std::println("Warning: this controller is paired in Windows Settings. Remove it there if "
                     "the connection is unreliable.");
    }
    if (!connection->FasterLinkAccepted())
    {
        std::println("Warning: Windows refused the faster connection setting.");
    }
    return std::move(*connection);
}

void PrintLinkParameters(const ControllerConnection& connection)
{
    const auto link = connection.CurrentLinkParameters();
    if (!link)
    {
        std::println("Connection interval unavailable ({})", Describe(link.error()));
        return;
    }
    const std::chrono::duration<double, std::milli> interval = link->connectionInterval;
    std::println("Connection interval {:.2f} ms, latency {}", interval.count(),
                 link->peripheralLatency);
}

} // namespace switch2::diagnostic
