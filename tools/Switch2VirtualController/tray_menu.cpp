#include "tray_menu.h"

#include "battery_warning.h"
#include "controller_list.h"
#include "controller_manager.h"
#include "session_status.h"
#include "wanted_controllers.h"

#include "switch2/bluetooth/types.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace switch2::emulation
{
namespace
{

using Overview = ControllerManager::Overview;

bool IsConnected(const ControllerView& controller)
{
    return controller.session && controller.session->state == SessionState::Connected &&
           !controller.session->stopping;
}

bool HasLowBattery(const ControllerView& controller)
{
    const auto& session = controller.session;
    return session && IsConnected(controller) && session->power && IsBatteryLow(*session->power);
}

std::string_view DescribeState(const ControllerView& controller)
{
    if (!controller.session)
    {
        switch (controller.presence)
        {
        case Presence::Ready:
            return "ready";
        case Presence::LooksForAnother:
            return "looking for another console or PC";
        case Presence::Away:
            break;
        }
        return "not connected";
    }
    if (controller.session->stopping)
    {
        return "disconnecting";
    }
    switch (controller.session->state)
    {
    case SessionState::Connected:
        return controller.session->attached ? "connected" : "connected, but not in Steam yet";
    case SessionState::Connecting:
        return "connecting";
    case SessionState::Waiting:
        break;
    }
    return "waiting: hold its sync button";
}

// The state, and what else is worth knowing while it is connected.
std::string DescribeController(const ControllerView& controller)
{
    std::string text(DescribeState(controller));
    if (!controller.session || !IsConnected(controller))
    {
        return text;
    }
    const auto& session = *controller.session;
    if (session.power)
    {
        text += std::format(", Battery: {}%", BatteryPercent(*session.power));
    }
    if (session.sound == SoundState::On)
    {
        text += ", sound on";
    }
    else if (session.sound == SoundState::NeedsHeadphones)
    {
        text += ", plug in headphones";
    }
    return text;
}

TrayItem MakeControllerItem(const ControllerView& controller)
{
    const auto command = [&controller](TrayAction action) {
        return TrayCommand{
            .action = action, .number = controller.number, .address = controller.address};
    };
    TrayItem item{.text = std::format(
                      "{}   {}   {}", controller.number,
                      bluetooth::FormatAddress(controller.address, bluetooth::AddressDisplay::Full),
                      DescribeController(controller)),
                  .checked = IsConnected(controller)};
    if (controller.session && !controller.session->problem.empty())
    {
        item.submenu.push_back({.text = "Problem: " + controller.session->problem});
    }
    if (!controller.session)
    {
        item.submenu.push_back({.text = "Connect", .command = command(TrayAction::Toggle)});
    }
    else if (!controller.session->stopping)
    {
        const bool isWaiting = controller.session->state == SessionState::Waiting;
        item.submenu.push_back({.text = isWaiting ? "Stop waiting" : "Disconnect",
                                .command = command(TrayAction::Toggle)});
    }
    if (controller.session && IsConnected(controller))
    {
        item.submenu.push_back({.text = "Play this PC's sound in its headphones",
                                .command = command(TrayAction::ToggleSound),
                                .checked = controller.session->sound != SoundState::Off});
    }
    item.submenu.push_back(
        {.text = "Delete from the list", .command = command(TrayAction::Delete)});
    return item;
}

TrayItem MakeVolumeItem(const Overview& overview)
{
    TrayItem item{.text = std::format("Headphone volume: {}", overview.volume)};
    for (unsigned volume = 0; volume <= overview.maximumVolume; ++volume)
    {
        item.submenu.push_back(
            {.text = std::to_string(volume),
             .command = TrayCommand{.action = TrayAction::SetVolume, .number = volume},
             .checked = volume == overview.volume});
    }
    return item;
}

} // namespace

std::vector<TrayItem> MakeTrayMenu(const Overview& overview)
{
    std::vector<TrayItem> items;
    if (!overview.problem.empty())
    {
        items.push_back({.text = "Problem: " + overview.problem});
    }
    for (const auto& controller : overview.controllers)
    {
        items.push_back(MakeControllerItem(controller));
    }
    if (overview.controllers.empty())
    {
        items.push_back({.text = "Hold a controller's sync button, then open this again"});
    }
    items.push_back({});
    if (std::ranges::any_of(overview.controllers, IsConnected))
    {
        items.push_back(MakeVolumeItem(overview));
    }
    if (overview.search != SearchState::Automatic)
    {
        items.push_back({.text = "Search for more controllers",
                         .command = TrayCommand{.action = TrayAction::ToggleSearch},
                         .checked = overview.search == SearchState::Requested});
    }
    items.push_back({.text = "Quit", .command = TrayCommand{.action = TrayAction::Quit}});
    return items;
}

TrayColour ChooseTrayColour(const Overview& overview)
{
    const auto& controllers = overview.controllers;
    if (!overview.problem.empty() || std::ranges::any_of(controllers, HasLowBattery))
    {
        return TrayColour::Red;
    }
    if (std::ranges::any_of(controllers, IsConnected))
    {
        return TrayColour::Green;
    }
    const bool isBusy = std::ranges::any_of(
        controllers, [](const auto& controller) { return controller.session.has_value(); });
    return isBusy ? TrayColour::Amber : TrayColour::Grey;
}

std::string MakeTooltip(const Overview& overview)
{
    std::string text = "Switch2Windows";
    if (!overview.problem.empty())
    {
        return text + "\nProblem: " + overview.problem;
    }
    bool any = false;
    for (const auto& controller : overview.controllers)
    {
        if (controller.session)
        {
            text += std::format("\n{}: {}", controller.number, DescribeController(controller));
            any = true;
        }
    }
    return any ? text : text + "\nNo controller connected";
}

std::vector<std::string> TrayNews::Update(const Overview& overview)
{
    std::vector<std::string> news;
    std::map<std::uint64_t, SessionState> states;
    for (const auto& controller : overview.controllers)
    {
        if (!controller.session || controller.session->stopping)
        {
            continue;
        }
        const auto state = controller.session->state;
        states.emplace(controller.address, state);
        const auto old = states_.find(controller.address);
        if (state != SessionState::Waiting ||
            (old != states_.end() && old->second == SessionState::Waiting))
        {
            continue;
        }
        const bool wasConnected = old != states_.end() && old->second == SessionState::Connected;
        news.push_back(std::format("Controller {}{}: hold its sync button until the lights sweep.",
                                   controller.number, wasConnected ? " lost its connection" : ""));
    }
    states_ = std::move(states);
    return news;
}

} // namespace switch2::emulation
