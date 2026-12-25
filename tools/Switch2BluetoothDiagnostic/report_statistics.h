#pragma once

#include <chrono>
#include <cstddef>
#include <optional>

namespace switch2::diagnostic
{

// Tracks how regularly input reports arrive.
class ReportStatistics
{
  public:
    using TimePoint = std::chrono::steady_clock::time_point;
    using Duration = std::chrono::steady_clock::duration;

    // Intervals this long or longer count as gaps.
    static constexpr std::chrono::milliseconds kGapThreshold{50};

    void Add(TimePoint receivedAt);

    [[nodiscard]] std::size_t Count() const;
    [[nodiscard]] std::size_t Gaps() const;
    [[nodiscard]] Duration LongestInterval() const;
    // Average rate between the first and last report. Zero until two reports have arrived.
    [[nodiscard]] double ReportsPerSecond() const;

  private:
    std::optional<TimePoint> first_;
    TimePoint last_;
    Duration longestInterval_{};
    std::size_t count_{};
    std::size_t gaps_{};
};

} // namespace switch2::diagnostic
