#pragma once

#include <chrono>
#include <cstddef>
#include <optional>

namespace switch2::diagnostic
{

// Tracks how regularly input reports arrive during a capture, including silence at either end.
class ReportStatistics
{
  public:
    using TimePoint = std::chrono::steady_clock::time_point;
    using Duration = std::chrono::steady_clock::duration;

    // Intervals this long or longer count as gaps.
    static constexpr std::chrono::milliseconds kGapThreshold{50};

    explicit ReportStatistics(TimePoint start);

    void Add(TimePoint receivedAt);
    // Counts the silence after the last report. Call once, when the capture ends.
    void Finish(TimePoint end);

    [[nodiscard]] std::size_t Count() const;
    // Gaps between reports or before the end. The wait for the first report is separate.
    [[nodiscard]] std::size_t Gaps() const;
    [[nodiscard]] Duration LongestInterval() const;
    [[nodiscard]] Duration DelayBeforeFirst() const;
    [[nodiscard]] Duration SilenceAtEnd() const;
    // Average from the first report to the end. Zero until two reports have arrived.
    [[nodiscard]] double ReportsPerSecond() const;

  private:
    void AddInterval(Duration interval);

    TimePoint start_;
    std::optional<TimePoint> first_;
    TimePoint last_;
    TimePoint end_;
    Duration longestInterval_{};
    std::size_t count_{};
    std::size_t gaps_{};
};

} // namespace switch2::diagnostic
