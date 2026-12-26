#include "switch2/sessions/session_status.h"

#include "switch2/protocol/input_report.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <mutex>
#include <print>
#include <ratio>
#include <string>
#include <string_view>

namespace switch2::sessions
{
namespace
{

std::string DescribeInput(const SessionView& view)
{
    using Milliseconds = std::chrono::duration<double, std::milli>;
    return std::format("{} reports per second, longest gap {:.1f} ms, app delay {:.2f} ms",
                       view.reportsPerSecond, Milliseconds(view.longestGap).count(),
                       Milliseconds(view.averageDelay).count());
}

} // namespace

void SessionStatus::PrintMessages()
{
    print_ = true;
}

void SessionStatus::SetState(SessionState state)
{
    const std::scoped_lock lock(mutex_);
    view_.state = state;
    if (state == SessionState::Connecting)
    {
        view_.problem.clear();
        view_.firmware.clear();
        view_.batteryMillivolts = 0;
        view_.power.reset();
        view_.reportsPerSecond = 0;
        view_.longestGap = {};
        view_.averageDelay = {};
        reports_ = 0;
    }
}

void SessionStatus::SetAttached(bool attached)
{
    const std::scoped_lock lock(mutex_);
    view_.attached = attached;
}

void SessionStatus::SetFirmware(std::string_view version)
{
    const std::scoped_lock lock(mutex_);
    view_.firmware = version;
}

void SessionStatus::SetPower(const protocol::PowerState& power)
{
    const std::scoped_lock lock(mutex_);
    view_.power = power;
}

void SessionStatus::CountReport(unsigned batteryMillivolts, Clock::time_point now)
{
    using namespace std::chrono_literals;
    const std::scoped_lock lock(mutex_);
    view_.batteryMillivolts = batteryMillivolts;
    if (reports_ == 0)
    {
        StartCounting(now);
        lastReport_ = now;
    }
    longestGap_ = std::max(longestGap_, now - lastReport_);
    lastReport_ = now;
    // Counts the gaps between reports, so the first one adds nothing.
    if (const auto elapsed = now - countingSince_; elapsed >= 1s)
    {
        view_.reportsPerSecond = static_cast<unsigned>(reports_ * 1s / elapsed);
        view_.longestGap = std::chrono::duration_cast<std::chrono::microseconds>(longestGap_);
        view_.averageDelay = std::chrono::duration_cast<std::chrono::microseconds>(
            delays_ > 0 ? totalDelay_ / delays_ : 0s);
        reports_ = 0;
        StartCounting(now);
    }
    ++reports_;
}

void SessionStatus::StartCounting(Clock::time_point now)
{
    countingSince_ = now;
    longestGap_ = {};
    totalDelay_ = {};
    delays_ = 0;
}

void SessionStatus::CountDelay(Clock::duration delay)
{
    const std::scoped_lock lock(mutex_);
    totalDelay_ += delay;
    ++delays_;
}

void SessionStatus::Inform(std::string_view message) const
{
    if (print_)
    {
        std::println("{}", message);
    }
}

void SessionStatus::InformAboutInput(Clock::time_point now)
{
    const auto view = View();
    if (view.reportsPerSecond > 0 && now >= nextInput_)
    {
        Inform(std::format("Input: {}.", DescribeInput(view)));
        nextInput_ = now + kInputInterval;
    }
}

void SessionStatus::Warn(std::string_view problem)
{
    if (print_)
    {
        std::println("Warning: {}.", problem);
    }
    Keep(problem);
}

void SessionStatus::Report(std::string_view problem)
{
    if (print_)
    {
        std::println("Controller: {}.", problem);
    }
    Keep(problem);
}

void SessionStatus::Keep(std::string_view problem)
{
    const std::scoped_lock lock(mutex_);
    view_.problem = problem;
}

SessionView SessionStatus::View() const
{
    const std::scoped_lock lock(mutex_);
    return view_;
}

} // namespace switch2::sessions
