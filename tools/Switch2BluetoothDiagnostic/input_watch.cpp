#include "input_watch.h"

#include "find_controller.h"
#include "report_statistics.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/common/console.h"
#include "switch2/protocol/input_report.h"

#include <chrono>
#include <expected>
#include <memory>
#include <mutex>
#include <print>
#include <string>
#include <string_view>
#include <thread>

namespace switch2::diagnostic
{

using namespace std::chrono_literals;
using bluetooth::ControllerConnection;
using bluetooth::InputReport;
using common::Describe;

void InputWatch::Restart()
{
    const std::scoped_lock lock(mutex_);
    statistics_ = ReportStatistics(std::chrono::steady_clock::now());
}

void InputWatch::Add(const InputReport& report)
{
    const std::scoped_lock lock(mutex_);
    statistics_.Add(report.receivedAt);
    latest_ = protocol::ParseCommonInputReport(report.data).value_or(latest_);
}

void InputWatch::Print(std::string_view when)
{
    const std::scoped_lock lock(mutex_);
    statistics_.Finish(std::chrono::steady_clock::now());
    std::println("Input {}: {:.0f} reports per second, longest gap {:.1f} ms, {} report(s)", when,
                 statistics_.ReportsPerSecond(),
                 Milliseconds(statistics_.LongestInterval()).count(), statistics_.Count());
}

protocol::CommonInputReport InputWatch::Latest() const
{
    const std::scoped_lock lock(mutex_);
    return latest_;
}

std::expected<std::shared_ptr<InputWatch>, std::string> WatchInput(ControllerConnection& connection)
{
    auto watch = std::make_shared<InputWatch>();
    const auto started =
        connection.StartInput(protocol::InputReportKind::Common,
                              [watch](const InputReport& report) { watch->Add(report); });
    if (!started)
    {
        return std::unexpected(Describe(started.error()));
    }
    std::this_thread::sleep_for(3s);
    watch->Print("before");
    watch->Restart();
    return watch;
}

} // namespace switch2::diagnostic
