#pragma once

#include "report_statistics.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/protocol/input_report.h"

#include <chrono>
#include <expected>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

namespace switch2::diagnostic
{

// Watches the input while something else uses the link.
class InputWatch
{
  public:
    void Restart();
    void Add(const bluetooth::InputReport& report);
    void Print(std::string_view when);
    [[nodiscard]] protocol::CommonInputReport Latest() const;

  private:
    mutable std::mutex mutex_;
    ReportStatistics statistics_{std::chrono::steady_clock::now()};
    protocol::CommonInputReport latest_;
};

// Starts input and watches it for a while first. The connection must outlive its use of the watch,
// which the callback shares.
[[nodiscard]] std::expected<std::shared_ptr<InputWatch>, std::string> WatchInput(
    bluetooth::ControllerConnection& connection);

} // namespace switch2::diagnostic
