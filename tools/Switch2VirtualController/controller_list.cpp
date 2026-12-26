#include "controller_list.h"

#include "selection.h"

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/advertisement.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

namespace switch2::emulation
{
namespace
{

using bluetooth::DiscoveredController;

std::string_view DescribeSignal(int decibels)
{
    constexpr int kStrong = -60;
    constexpr int kMedium = -75;
    if (decibels >= kStrong)
    {
        return "strong";
    }
    return decibels >= kMedium ? "medium" : "weak";
}

} // namespace

void ControllerList::Add(const DiscoveredController& controller, Clock::time_point now)
{
    if (controller.advertisement.model != protocol::ControllerModel::ProController2)
    {
        return;
    }
    const Entry entry{.controller = controller, .lastSeen = now};
    const auto same = std::ranges::find(
        entries_, controller.address, [](const Entry& known) { return known.controller.address; });
    if (same != entries_.end())
    {
        *same = entry;
        return;
    }
    if (entries_.size() < kMaximumEntries)
    {
        entries_.push_back(entry);
        return;
    }
    const auto oldest = std::ranges::min_element(entries_, {}, &Entry::lastSeen);
    if (now - oldest->lastSeen > kKeepTime)
    {
        *oldest = entry;
    }
}

std::optional<std::uint64_t> ControllerList::Choose(char key) const
{
    if (key < '1' || key > '9')
    {
        return std::nullopt;
    }
    const auto index = static_cast<std::size_t>(key - '1');
    if (index >= entries_.size())
    {
        return std::nullopt;
    }
    return entries_[index].controller.address;
}

std::string ControllerList::Format(std::uint64_t ownAddress, std::string_view problem,
                                   Clock::time_point now) const
{
    std::string text = "Switch2Windows: use a Switch 2 Pro Controller in Steam\n\n"
                       "To make a controller appear or become ready:\n"
                       "  - hold its sync button until the lights sweep, or\n"
                       "  - press any button, if it is already paired with this PC.\n\n";
    if (!problem.empty())
    {
        text += std::format("Problem: {}. Trying again.\n\n", problem);
    }
    if (entries_.empty())
    {
        text += "Looking for controllers...\n";
    }
    for (std::size_t i = 0; i < entries_.size(); ++i)
    {
        const auto& [controller, lastSeen] = entries_[i];
        std::string_view state = "ready";
        if (now - lastSeen > kReadyTime)
        {
            state = "not ready";
        }
        else if (!tools::IsReadyToConnect(controller, std::nullopt, ownAddress))
        {
            state = "looking for another console or PC";
        }
        text += std::format(
            "  {}  Pro Controller 2  {}  {:<6} signal  {}\n", i + 1,
            bluetooth::FormatAddress(controller.address, bluetooth::AddressDisplay::Full),
            DescribeSignal(controller.signalStrengthDbm), state);
    }
    text += entries_.empty() ? "\nQ: quit\n" : "\nNumber: connect that controller   Q: quit\n";
    return text;
}

} // namespace switch2::emulation
