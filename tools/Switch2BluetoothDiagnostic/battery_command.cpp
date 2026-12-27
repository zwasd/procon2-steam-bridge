#include "commands.h"
#include "find_controller.h"
#include "input_watch.h"
#include "options.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/common/console.h"
#include "switch2/common/errors.h"
#include "switch2/protocol/format_bytes.h"
#include "switch2/protocol/input_report.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <expected>
#include <print>
#include <span>
#include <thread>

namespace switch2::diagnostic
{

using namespace std::chrono_literals;
using common::Describe;
using common::StopRequested;

Result Battery(const Options& options)
{
    auto connection = ConnectToController(options);
    if (!connection)
    {
        return std::unexpected(connection.error());
    }
    const auto watch = WatchInput(*connection);
    if (!watch)
    {
        return std::unexpected(watch.error());
    }
    constexpr int kReads = 3;
    for (int i = 0; i < kReads && !StopRequested(); ++i)
    {
        const auto start = std::chrono::steady_clock::now();
        const auto report = connection->ReceiveProReport();
        const Milliseconds elapsed = std::chrono::steady_clock::now() - start;
        if (!report)
        {
            return std::unexpected(Describe(report.error()));
        }
        const auto shown = std::span(*report).first(std::min<std::size_t>(report->size(), 12));
        std::println("Received {} bytes in {:.0f} ms:{}", report->size(), elapsed.count(),
                     protocol::FormatBytes(shown));
        if (const auto power = protocol::ParsePowerState(*report); power)
        {
            std::println("  Level {} of {}, charging: {}, external power: {}, {} mV", power->level,
                         protocol::PowerState::kFullLevel, power->charging, power->externalPower,
                         (*watch)->Latest().batteryMillivolts);
        }
        else
        {
            std::println("  No usable battery level.");
        }
        (*watch)->Print("while asking");
        (*watch)->Restart();
        std::this_thread::sleep_for(1s);
        (*watch)->Print("afterwards");
        (*watch)->Restart();
    }
    return {};
}

} // namespace switch2::diagnostic
