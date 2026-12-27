#include "switch2/sessions/wake_event.h"

#include <windows.h>

namespace switch2::sessions
{

WakeEvent::WakeEvent() : handle_(CreateEventW(nullptr, FALSE, FALSE, nullptr)) {}

void WakeEvent::Signal() const
{
    if (handle_)
    {
        SetEvent(handle_.get());
    }
}

} // namespace switch2::sessions
