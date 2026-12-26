#include "tray_menu.h"

#include "switch2/bluetooth/types.h"
#include "switch2/sessions/battery_warning.h"
#include "switch2/sessions/controller_list.h"
#include "switch2/sessions/controller_manager.h"
#include "switch2/sessions/session_status.h"
#include "switch2/sessions/wanted_controllers.h"

#include <algorithm>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace switch2::tray
{
namespace
{

using Overview = sessions::ControllerManager::Overview;

// The state, and what else is worth knowing while it is connected.
std::string DescribeController(const sessions::ControllerView& controller)
{
    std::string text(DescribeState(controller));
    if (!controller.session || !IsConnected(controller))
    {
        return text;
    }
    const auto& session = *controller.session;
    if (session.power)
    {
        text += std::format(", Battery: {}%", sessions::BatteryPercent(*session.power));
    }
    if (session.sound == sessions::SoundState::On)
    {
        text += ", sound on";
    }
    else if (session.sound == sessions::SoundState::NeedsHeadphones)
    {
        text += ", plug in headphones";
    }
    return text;
}

// In words, and without the exact value, because a menu has no slider.
TrayItem MakeVolumeItem(const sessions::ControllerView& controller, unsigned maximum)
{
    TrayItem item{.text = "Headphone volume"};
    const auto add = [&](std::string text, unsigned from, unsigned to, unsigned volume) {
        item.submenu.push_back({.text = std::move(text),
                                .command = TrayCommand{.action = TrayAction::SetVolume,
                                                       .number = controller.number,
                                                       .address = controller.address,
                                                       .volume = volume},
                                .checked = controller.volume >= from && controller.volume <= to});
    };
    const unsigned low = maximum / 3;
    const unsigned medium = maximum * 2 / 3;
    add("Silent", 0, 0, 0);
    add("Low", 1, low, low);
    add("Medium", low + 1, medium, medium);
    add("High", medium + 1, maximum, maximum);
    return item;
}

TrayItem MakeControllerItem(const sessions::ControllerView& controller, unsigned maximumVolume,
                            bool bluetoothOff)
{
    const auto command = [&controller](TrayAction action) {
        return TrayCommand{
            .action = action, .number = controller.number, .address = controller.address};
    };
    TrayItem item{.text = std::format(
                      "{}   {}   {}", sessions::DisplayName(controller),
                      bluetooth::FormatAddress(controller.address, bluetooth::AddressDisplay::Full),
                      DescribeController(controller)),
                  .checked = IsConnected(controller)};
    if (controller.session && !controller.session->problem.empty())
    {
        item.submenu.push_back({.text = "Problem: " + controller.session->problem});
    }
    if (!controller.session)
    {
        if (!bluetoothOff)
        {
            item.submenu.push_back({.text = "Connect", .command = command(TrayAction::Toggle)});
        }
    }
    else if (!controller.session->stopping)
    {
        const bool isWaiting = controller.session->state == sessions::SessionState::Waiting;
        item.submenu.push_back({.text = isWaiting ? "Stop waiting" : "Disconnect",
                                .command = command(TrayAction::Toggle)});
    }
    item.submenu.push_back({.text = "Play this PC's sound in its headphones",
                            .command = command(TrayAction::ToggleSound),
                            .checked = WantsSound(controller)});
    item.submenu.push_back(MakeVolumeItem(controller, maximumVolume));
    item.submenu.push_back(
        {.text = "Delete from the list",
         .submenu = {{.text = "Yes, delete it", .command = command(TrayAction::Delete)}}});
    return item;
}

} // namespace

bool IsConnected(const sessions::ControllerView& controller)
{
    return controller.session && controller.session->state == sessions::SessionState::Connected &&
           !controller.session->stopping;
}

bool WantsSound(const sessions::ControllerView& controller)
{
    // While connected it goes off by itself if it fails.
    return controller.session && IsConnected(controller)
               ? controller.session->sound != sessions::SoundState::Off
               : controller.sound;
}

bool HasLowBattery(const sessions::ControllerView& controller)
{
    const auto& session = controller.session;
    return session && IsConnected(controller) && session->power &&
           sessions::IsBatteryLow(*session->power);
}

std::string_view DescribeState(const sessions::ControllerView& controller)
{
    if (!controller.session)
    {
        switch (controller.presence)
        {
        case sessions::Presence::Ready:
            return "ready";
        case sessions::Presence::LooksForAnother:
            return "looking for another console or PC";
        case sessions::Presence::Away:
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
    case sessions::SessionState::Connected:
        return controller.session->attached ? "connected" : "connected, but not in Steam yet";
    case sessions::SessionState::Connecting:
        return "connecting";
    case sessions::SessionState::Waiting:
        break;
    }
    return "waiting: hold its sync button";
}

std::vector<TrayItem> MakeTrayMenu(const Overview& overview, bool startsWithWindows)
{
    std::vector<TrayItem> items;
    if (!overview.problem.empty())
    {
        items.push_back(
            {.text = overview.bluetoothOff ? overview.problem : "Problem: " + overview.problem});
    }
    std::vector<TrayItem> controllers;
    controllers.reserve(overview.controllers.size());
    for (const auto& controller : overview.controllers)
    {
        controllers.push_back(
            MakeControllerItem(controller, overview.maximumVolume, overview.bluetoothOff));
    }
    if (overview.bluetoothOff)
    {
        if (!controllers.empty())
        {
            items.push_back({.text = "Controller settings", .submenu = std::move(controllers)});
        }
    }
    else
    {
        items.append_range(std::move(controllers));
    }
    if (overview.controllers.empty() && !overview.bluetoothOff)
    {
        items.push_back({.text = "Hold a controller's sync button, then open this again"});
    }
    items.push_back({});
    if (!overview.bluetoothOff)
    {
        items.push_back({.text = "Search for controllers",
                         .command = TrayCommand{.action = TrayAction::ToggleSearch},
                         .checked = overview.search != sessions::SearchState::Off});
    }
    items.push_back({.text = "Start with Windows",
                     .command = TrayCommand{.action = TrayAction::ToggleStartup},
                     .checked = startsWithWindows});
    items.push_back({.text = "Quit", .command = TrayCommand{.action = TrayAction::Quit}});
    return items;
}

TrayColour ChooseTrayColour(const Overview& overview)
{
    const auto& controllers = overview.controllers;
    if (overview.bluetoothOff)
    {
        return TrayColour::Grey; // The user chose that.
    }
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
        return text + (overview.bluetoothOff ? "\n" : "\nProblem: ") + overview.problem;
    }
    bool any = false;
    for (const auto& controller : overview.controllers)
    {
        if (controller.session)
        {
            text += std::format("\n{}: {}", sessions::DisplayName(controller),
                                DescribeController(controller));
            any = true;
        }
    }
    return any ? text : text + "\nNo controller connected";
}

} // namespace switch2::tray
