#include "switch2/bluetooth/link_monitor.h"

#include <mutex>

namespace switch2::bluetooth
{

void LinkMonitor::OnStatusChanged(bool connectedNow)
{
    const std::scoped_lock lock(mutex_);
    // The event for the initial connection may arrive after Arm.
    if (armed_ && (!connectedNow || initialConnectionSeen_))
    {
        dropped_ = true;
    }
    initialConnectionSeen_ = connectedNow;
}

void LinkMonitor::Arm(bool connectedNow)
{
    const std::scoped_lock lock(mutex_);
    armed_ = true;
    dropped_ = !connectedNow;
}

bool LinkMonitor::WasDropped() const noexcept
{
    return dropped_;
}

} // namespace switch2::bluetooth
