#include "commands.h"
#include "find_controller.h"
#include "options.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/bluetooth/types.h"
#include "switch2/common/console.h"
#include "switch2/common/errors.h"
#include "switch2/core/latest_rumble.h"
#include "switch2/protocol/rumble.h"

#include <chrono>
#include <cstdint>
#include <expected>
#include <print>
#include <thread>

namespace switch2::diagnostic
{
namespace
{

using namespace std::chrono_literals;
using common::Describe;
using common::StopRequested;

constexpr std::uint16_t kTestAmplitude = protocol::kMaximumRumbleAmplitude / 10 - 1;
constexpr auto kTestDuration = 500ms;

} // namespace

Result Rumble(const Options& options)
{
    auto connection = ConnectToController(options);
    if (!connection)
    {
        return std::unexpected(connection.error());
    }
    using Reports = core::RumbleSequence;
    Reports sequence;
    const auto send = [&](const protocol::RumbleReport& report) {
        const auto next = std::chrono::steady_clock::now() + Reports::kInterval;
        auto sent = connection->SendRumble(report);
        std::this_thread::sleep_until(next);
        return sent;
    };
    const auto vibrate = [&] {
        const auto report = sequence.Next(protocol::MakeRumble(kTestAmplitude));
        return report ? send(*report) : std::expected<void, bluetooth::BluetoothError>{};
    };

    std::println("Vibrating weakly for {}...", kTestDuration);
    // The first report also looks up the characteristic, which can take half a second.
    auto vibrated = vibrate();
    int reports = 1;
    const auto start = std::chrono::steady_clock::now();
    while (vibrated && !StopRequested() && std::chrono::steady_clock::now() - start < kTestDuration)
    {
        vibrated = vibrate();
        ++reports;
    }
    // Sent even after an error, and repeated because the controller does not confirm them.
    int stops = 0;
    while (const auto report = sequence.Next(protocol::MakeRumble(0)))
    {
        stops += send(*report) ? 1 : 0;
    }
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    std::println("Sent {} rumble and {} of {} stop reports in {:.2f} s.", reports, stops,
                 Reports::kStopReports, elapsed.count());
    // Lets the last reports leave before the link closes.
    std::this_thread::sleep_for(200ms);
    if (!vibrated)
    {
        return std::unexpected(Describe(vibrated.error()));
    }
    if (stops == 0)
    {
        return std::unexpected("could not send the stop report; if the controller still vibrates, "
                               "hold its sync button to turn it off");
    }
    return {};
}

} // namespace switch2::diagnostic
