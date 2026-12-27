#pragma once

#include <atomic>
#include <mutex>

namespace switch2::bluetooth
{

// Decides whether a connection has dropped since it was established. Windows only says that the
// status changed and what it is now, so a quick drop and reconnection looks like two "connected"
// events. Once the initial connection has been seen, any further event therefore means a drop.
class LinkMonitor
{
  public:
    void OnStatusChanged(bool connectedNow);
    // Call once the connection is ready to use. Earlier drops are forgotten.
    void Arm(bool connectedNow);
    [[nodiscard]] bool WasDropped() const noexcept;

  private:
    std::mutex mutex_;
    bool armed_{};
    bool initialConnectionSeen_{};
    std::atomic<bool> dropped_;
};

} // namespace switch2::bluetooth
