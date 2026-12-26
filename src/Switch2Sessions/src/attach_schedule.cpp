#include "switch2/sessions/attach_schedule.h"

#include <utility>

namespace switch2::sessions
{

void AttachSchedule::Update(bool connected, Clock::time_point now)
{
    if (connected)
    {
        lastConnected_ = now;
        if (std::exchange(gone_, false))
        {
            attachDue_ = true;
        }
    }
    else if (!gone_ && now - lastConnected_ >= kGracePeriod)
    {
        gone_ = true;
        attachDue_ = false;
    }
}

bool AttachSchedule::IsGone() const
{
    return gone_;
}

bool AttachSchedule::TakeAttach()
{
    return std::exchange(attachDue_, false);
}

} // namespace switch2::sessions
