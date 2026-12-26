#pragma once

#include <chrono>

namespace switch2::emulation
{

// Decides when the virtual controller should be attached to Windows, so that games see it only
// while there is a real one. A short loss of connection does not count, because a game may not cope
// with its controller being removed.
class AttachSchedule
{
  public:
    using Clock = std::chrono::steady_clock;

    static constexpr std::chrono::seconds kGracePeriod{30};

    // Call this often. `connected` says whether the real controller is sending input now.
    void Update(bool connected, Clock::time_point now);

    // True until the controller first connects, and again once it has been away for too long.
    [[nodiscard]] bool IsGone() const;

    // True once each time the controller comes back from being gone. If the user detaches it
    // meanwhile, that choice is kept.
    [[nodiscard]] bool TakeAttach();

  private:
    bool gone_{true};
    bool attachDue_{};
    Clock::time_point lastConnected_;
};

} // namespace switch2::emulation
