#include "capture.h"

#include "report_statistics.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/protocol/input_report.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <iterator>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace switch2::diagnostic
{

void ReportQueue::Push(bluetooth::InputReport report)
{
    const std::scoped_lock lock(mutex_);
    if (reports_.size() >= kCapacity)
    {
        ++dropped_;
        return;
    }
    reports_.push_back(std::move(report));
}

std::vector<bluetooth::InputReport> ReportQueue::TakeAll()
{
    const std::scoped_lock lock(mutex_);
    return std::exchange(reports_, {});
}

std::size_t ReportQueue::Dropped() const
{
    const std::scoped_lock lock(mutex_);
    return dropped_;
}

std::string FormatReport(const bluetooth::InputReport& report,
                         std::chrono::steady_clock::time_point start)
{
    const auto elapsed =
        std::chrono::duration_cast<std::chrono::microseconds>(report.receivedAt - start);
    std::string line = std::format("{},{},", elapsed.count(), report.data.size());
    for (const std::byte value : report.data)
    {
        std::format_to(std::back_inserter(line), "{:02x}", std::to_integer<unsigned>(value));
    }
    line += '\n';
    return line;
}

std::string PressTracker::Update(const protocol::CommonInputReport& report)
{
    std::uint32_t pressed = report.buttons & ~previous_;
    previous_ = report.buttons;
    std::string names;
    while (pressed != 0)
    {
        const std::uint32_t bit = pressed & (~pressed + 1U); // The lowest one set.
        pressed &= ~bit;
        if (!names.empty())
        {
            names += ", ";
        }
        const auto name = protocol::ToString(static_cast<protocol::Button>(bit));
        names += name == "unknown" ? std::format("unknown {:#010x}", bit) : std::string(name);
    }
    return names;
}

std::expected<void, std::string> CheckCapture(CaptureEnd end, const ReportStatistics& statistics,
                                              std::size_t dropped)
{
    using namespace std::chrono_literals;
    switch (end)
    {
    case CaptureEnd::Disconnected:
        return std::unexpected("the controller disconnected");
    case CaptureEnd::FileFull:
        return std::unexpected("the capture file reached its size limit");
    case CaptureEnd::FileError:
        return std::unexpected("the capture file could not be written completely");
    case CaptureEnd::Stopped:
        if (statistics.Count() == 0)
        {
            return std::unexpected("stopped before any input reports arrived");
        }
        break;
    case CaptureEnd::Completed:
        if (statistics.Count() == 0)
        {
            return std::unexpected("connected, but no input reports arrived; the controller may "
                                   "need a setup command first");
        }
        break;
    }
    if (statistics.SilenceAtEnd() >= 1s)
    {
        return std::unexpected("input reports stopped arriving before the capture ended");
    }
    if (dropped > 0)
    {
        return std::unexpected("some reports were dropped because the PC could not keep up");
    }
    return {};
}

} // namespace switch2::diagnostic
