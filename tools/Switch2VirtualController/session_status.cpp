#include "session_status.h"

#include <chrono>
#include <mutex>
#include <print>
#include <string_view>

namespace switch2::emulation
{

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
        view_.reportsPerSecond = 0;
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

void SessionStatus::CountReport(unsigned batteryMillivolts, Clock::time_point now)
{
    using namespace std::chrono_literals;
    const std::scoped_lock lock(mutex_);
    view_.batteryMillivolts = batteryMillivolts;
    if (reports_ == 0)
    {
        countingSince_ = now;
    }
    // Counts the gaps between reports, so the first one adds nothing.
    if (const auto elapsed = now - countingSince_; elapsed >= 1s)
    {
        view_.reportsPerSecond = static_cast<unsigned>(reports_ * 1s / elapsed);
        reports_ = 0;
        countingSince_ = now;
    }
    ++reports_;
}

void SessionStatus::Inform(std::string_view message) const
{
    if (print_)
    {
        std::println("{}", message);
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

} // namespace switch2::emulation
