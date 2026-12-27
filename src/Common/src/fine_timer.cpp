#include "switch2/common/fine_timer.h"

#include <windows.h>

#include <timeapi.h>

namespace switch2::common
{

FineTimer::FineTimer() : active_(timeBeginPeriod(1) == TIMERR_NOERROR) {}

FineTimer::~FineTimer()
{
    if (active_)
    {
        timeEndPeriod(1);
    }
}

} // namespace switch2::common
