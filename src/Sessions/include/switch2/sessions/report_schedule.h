#pragma once

#include <chrono>
#include <optional>

namespace switch2::sessions
{

// Decides when the host gets an input report: soon if the controller sent something new, and
// otherwise regularly. Never more often than the descriptors promise, because a host that reads at
// that speed would fall further and further behind, and act on old input.
class ReportSchedule
{
  public:
    using Clock = std::chrono::steady_clock;

    // How often the published descriptors let the host ask for input.
    static constexpr std::chrono::milliseconds kInterval{4};
    // Old input is repeated less often, so that new input rarely has to wait for its turn.
    static constexpr std::chrono::milliseconds kRepeatInterval{16};

    // `start` is when the host connected.
    explicit ReportSchedule(Clock::time_point start)
        : start_(start), earliest_(start), regular_(start)
    {
    }

    [[nodiscard]] Clock::time_point Start() const
    {
        return start_;
    }

    // `newest` is when the newest input arrived, or nothing if that is unknown.
    [[nodiscard]] bool IsDue(std::optional<Clock::time_point> newest, Clock::time_point now) const;
    // How long to wait if nothing new arrives. At most kInterval.
    [[nodiscard]] std::chrono::milliseconds WaitTime(std::optional<Clock::time_point> newest,
                                                     Clock::time_point now) const;

    // Call this after sending. Returns how long the input waited, or nothing if it was not new.
    std::optional<Clock::duration> Sent(std::optional<Clock::time_point> newest,
                                        Clock::time_point now);
    // Call this instead if the host was not ready. New input is then due as soon as it is.
    void NotSent(Clock::time_point now);

  private:
    [[nodiscard]] bool IsNew(std::optional<Clock::time_point> newest) const;

    Clock::time_point start_;
    Clock::time_point earliest_;                // For new input.
    Clock::time_point regular_;                 // For anything else.
    std::optional<Clock::time_point> lastSent_; // When the input that was sent last arrived.
};

} // namespace switch2::sessions
