#include "switch2/sessions/wake_event.h"

#include <windows.h>

namespace switch2::sessions
{

WakeEvent::WakeEvent() : handle_(CreateEventW(nullptr, FALSE, FALSE, nullptr)) {}

WakeEvent::~WakeEvent()
{
    if (handle_ != nullptr)
    {
        CloseHandle(handle_);
    }
}

void WakeEvent::Signal() const
{
    if (handle_ != nullptr)
    {
        SetEvent(handle_);
    }
}

} // namespace switch2::sessions
