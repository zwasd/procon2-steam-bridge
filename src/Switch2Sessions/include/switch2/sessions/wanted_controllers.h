#pragma once

#include "switch2/bluetooth/types.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <stop_token>

namespace switch2::sessions
{

enum class SearchState : std::uint8_t
{
    Off,       // Stopped by the user, or nobody needs it.
    Automatic, // None is connected, or a session waits for one.
    Requested, // By the user.
};

// Lets several controllers share one scan, and decides when it runs. Each session says which
// controller it waits for. The scan pauses while one of them connects, so that the two never
// compete for the radio.
class WantedControllers
{
  public:
    using Clock = std::chrono::steady_clock;

    // A requested search ends after this long, in case the user forgets it.
    static constexpr std::chrono::seconds kSearchTime{60};

    // Whether the user can see the list now, as at first. Otherwise there is no automatic search
    // unless a session waits, so that a program in the background does not search all day.
    // A requested search ends with it, because the user no longer sees its result. So does the
    // user's wish not to search.
    void SetWatched(bool watched);
    // This PC's Bluetooth address, or zero if it is unknown.
    void SetOwnAddress(std::uint64_t address);

    // For the scan. True if a session was waiting for this controller, which is then connecting.
    [[nodiscard]] bool Report(const bluetooth::DiscoveredController& controller);
    [[nodiscard]] bool NeedsScan(Clock::time_point now) const;
    // Waits until a scan is needed. Returns at once if a stop is requested.
    void WaitUntilScanNeeded(const std::stop_token& stopToken);

    // For the user. Starts a search if there is none, or stops it. The scan still runs while a
    // session waits, so end those that should not. There is no automatic search again until the
    // user asks for one, a controller connects, or the list is opened or closed.
    void ToggleSearch(Clock::time_point now);
    [[nodiscard]] SearchState Search(Clock::time_point now) const;

    // For a session. Starts waiting, and returns the controller once the scan has seen it ready.
    // Only what is seen after the first call counts.
    [[nodiscard]] std::optional<bluetooth::DiscoveredController> Find(std::uint64_t address);
    // The same, but waits for it. Nothing if a stop is requested, which also ends the waiting.
    [[nodiscard]] std::optional<bluetooth::DiscoveredController> WaitFor(
        std::uint64_t address, const std::stop_token& stopToken);
    // Call this once connected. Ends a requested search.
    void SetConnected(std::uint64_t address);
    // Call this after a failure or a lost connection, or to stop waiting.
    void Release(std::uint64_t address);

  private:
    [[nodiscard]] bool NeedsScanLocked(Clock::time_point now) const;
    [[nodiscard]] SearchState SearchLocked(Clock::time_point now) const;

    mutable std::mutex mutex_;
    std::condition_variable_any changed_; // Signalled after a change that others may wait for.
    std::uint64_t ownAddress_{};
    bool watched_{true};
    bool stopped_{}; // By the user.
    std::map<std::uint64_t, std::optional<bluetooth::DiscoveredController>> wanted_;
    std::set<std::uint64_t> connected_;
    std::optional<Clock::time_point> searchEnd_;
};

} // namespace switch2::sessions
