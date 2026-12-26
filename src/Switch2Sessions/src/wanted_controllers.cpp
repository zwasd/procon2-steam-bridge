#include "switch2/sessions/wanted_controllers.h"

#include "switch2/bluetooth/types.h"
#include "switch2/common/selection.h"

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <optional>
#include <stop_token>
#include <utility>

namespace switch2::sessions
{

void WantedControllers::SetOwnAddress(std::uint64_t address)
{
    const std::scoped_lock lock(mutex_);
    ownAddress_ = address;
}

void WantedControllers::SetWatched(bool watched)
{
    const std::scoped_lock lock(mutex_);
    if (std::exchange(watched_, watched) != watched)
    {
        stopped_ = false;
    }
    if (!watched)
    {
        searchEnd_.reset();
    }
    changed_.notify_all();
}

bool WantedControllers::Report(const bluetooth::DiscoveredController& controller)
{
    const std::scoped_lock lock(mutex_);
    const auto wanted = wanted_.find(controller.address);
    if (wanted == wanted_.end() || wanted->second ||
        !common::IsProControllerReady(controller, std::nullopt, ownAddress_))
    {
        return false;
    }
    wanted->second = controller;
    changed_.notify_all();
    return true;
}

bool WantedControllers::NeedsScan(Clock::time_point now) const
{
    const std::scoped_lock lock(mutex_);
    return NeedsScanLocked(now);
}

void WantedControllers::WaitUntilScanNeeded(const std::stop_token& stopToken)
{
    std::unique_lock lock(mutex_);
    // Time alone only ends a search, so nothing is missed by waiting for a change.
    changed_.wait(lock, stopToken, [this] { return NeedsScanLocked(Clock::now()); });
}

bool WantedControllers::NeedsScanLocked(Clock::time_point now) const
{
    const bool isConnecting =
        std::ranges::any_of(wanted_, [](const auto& entry) { return entry.second.has_value(); });
    return !isConnecting && SearchLocked(now) != SearchState::Off;
}

void WantedControllers::ToggleSearch(Clock::time_point now)
{
    const std::scoped_lock lock(mutex_);
    stopped_ = SearchLocked(now) != SearchState::Off;
    if (stopped_)
    {
        searchEnd_.reset();
    }
    else
    {
        searchEnd_ = now + kSearchTime;
    }
    changed_.notify_all();
}

SearchState WantedControllers::Search(Clock::time_point now) const
{
    const std::scoped_lock lock(mutex_);
    return SearchLocked(now);
}

SearchState WantedControllers::SearchLocked(Clock::time_point now) const
{
    const bool isAwaited =
        std::ranges::any_of(wanted_, [](const auto& entry) { return !entry.second; });
    if (isAwaited || (connected_.empty() && watched_ && !stopped_))
    {
        return SearchState::Automatic;
    }
    return searchEnd_ && now < *searchEnd_ ? SearchState::Requested : SearchState::Off;
}

std::optional<bluetooth::DiscoveredController> WantedControllers::Find(std::uint64_t address)
{
    const std::scoped_lock lock(mutex_);
    const auto [entry, isNew] = wanted_.try_emplace(address);
    if (isNew)
    {
        changed_.notify_all();
    }
    return entry->second;
}

std::optional<bluetooth::DiscoveredController> WantedControllers::WaitFor(
    std::uint64_t address, const std::stop_token& stopToken)
{
    std::unique_lock lock(mutex_);
    wanted_.try_emplace(address);
    changed_.notify_all();
    changed_.wait(lock, stopToken, [&] { return wanted_[address].has_value(); });
    if (stopToken.stop_requested())
    {
        wanted_.erase(address);
        changed_.notify_all();
        return std::nullopt;
    }
    return wanted_[address];
}

void WantedControllers::SetConnected(std::uint64_t address)
{
    const std::scoped_lock lock(mutex_);
    wanted_.erase(address);
    connected_.insert(address);
    stopped_ = false;
    searchEnd_.reset();
    changed_.notify_all();
}

void WantedControllers::Release(std::uint64_t address)
{
    const std::scoped_lock lock(mutex_);
    wanted_.erase(address);
    connected_.erase(address);
    changed_.notify_all();
}

} // namespace switch2::sessions
