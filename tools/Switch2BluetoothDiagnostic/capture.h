#pragma once

#include "report_statistics.h"
#include "switch2/bluetooth/connection.h"
#include "switch2/protocol/input_report.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <mutex>
#include <string>
#include <vector>

namespace switch2::diagnostic
{

// Hands reports from the Bluetooth thread to the thread that writes the file.
class ReportQueue
{
  public:
    static constexpr std::size_t kCapacity = 10'000;

    // Drops the report if the queue is full.
    void Push(bluetooth::InputReport report);
    [[nodiscard]] std::vector<bluetooth::InputReport> TakeAll();
    [[nodiscard]] std::size_t Dropped() const;

  private:
    mutable std::mutex mutex_;
    std::vector<bluetooth::InputReport> reports_;
    std::size_t dropped_{};
};

// One CSV line: microseconds since `start`, length, and the report in hexadecimal.
[[nodiscard]] std::string FormatReport(const bluetooth::InputReport& report,
                                       std::chrono::steady_clock::time_point start);

// Names the buttons that became pressed since the last report, separated by commas.
class PressTracker
{
  public:
    [[nodiscard]] std::string Update(const protocol::CommonInputReport& report);

  private:
    std::uint32_t previous_{};
};

enum class CaptureEnd : std::uint8_t
{
    Completed, // Ran for the requested time.
    Stopped,   // The user pressed Ctrl+C.
    Disconnected,
    FileFull,
    FileError,
};

// Explains why a capture cannot be trusted, if so.
[[nodiscard]] std::expected<void, std::string> CheckCapture(CaptureEnd end,
                                                            const ReportStatistics& statistics,
                                                            std::size_t dropped);

} // namespace switch2::diagnostic
