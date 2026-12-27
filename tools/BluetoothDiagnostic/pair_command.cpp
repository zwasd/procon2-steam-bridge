#include "commands.h"
#include "find_controller.h"
#include "options.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/bluetooth/scanner.h"
#include "switch2/bluetooth/types.h"
#include "switch2/common/console.h"
#include "switch2/common/errors.h"

#include <algorithm>
#include <cstdint>
#include <expected>
#include <print>
#include <vector>

namespace switch2::diagnostic
{

using common::Describe;
using common::StopRequested;

Result Pair(const Options& options)
{
    auto connection = ConnectToController(options);
    if (!connection)
    {
        return std::unexpected(connection.error());
    }
    const auto ownAddress = bluetooth::AdapterAddress();
    if (!ownAddress)
    {
        return std::unexpected(Describe(ownAddress.error()));
    }
    const auto printHosts = [&](const std::vector<std::uint64_t>& hosts) {
        std::println("The controller knows {} host address(es).", hosts.size());
        for (const std::uint64_t host : hosts)
        {
            std::println("  {}{}", bluetooth::FormatAddress(host, AddressDisplayFor(options)),
                         host == *ownAddress ? "  (this PC)" : "");
        }
    };
    const auto before = connection->Commands().ReadPairedHosts();
    if (!before)
    {
        return std::unexpected(Describe(before.error()));
    }
    printHosts(*before);
    if (!options.replaceConsole)
    {
        std::println("Nothing was changed. Add --replace-console to pair it with this PC.");
        return {};
    }
    if (StopRequested())
    {
        return std::unexpected("stopped before pairing");
    }
    if (const auto paired = connection->Commands().PairWith(*ownAddress); !paired)
    {
        return std::unexpected(Describe(paired.error()));
    }
    const auto after = connection->Commands().ReadPairedHosts();
    if (!after)
    {
        return std::unexpected("could not check the pairing: " + Describe(after.error()));
    }
    printHosts(*after);
    if (!std::ranges::contains(*after, *ownAddress))
    {
        return std::unexpected("the controller did not store this PC");
    }
    std::println("Paired. Any button should now reconnect the controller to this PC.");
    return {};
}

} // namespace switch2::diagnostic
