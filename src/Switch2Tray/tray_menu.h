#pragma once

#include "switch2/sessions/controller_list.h"
#include "switch2/sessions/controller_manager.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace switch2::tray
{

// What the tray icon shows. Nothing here uses Windows, so that it can be tested.

enum class TrayAction : std::uint8_t
{
    Toggle, // Connects or disconnects.
    ToggleSound,
    Delete,
    SetVolume,
    ToggleSearch,
    Rename,        // To the text in the panel.
    ToggleStartup, // With Windows.
    Quit,
    // These only change what the panel shows.
    OpenSettings,
    OpenController,
    AskToRename,
    AskToDelete,
    Cancel, // One of these two.
    GoBack,
};

struct TrayCommand
{
    TrayAction action{};
    unsigned number{};       // The controller.
    std::uint64_t address{}; // The same. Its number may be reused while the menu is open.
    unsigned volume{};       // Only to set it.

    bool operator==(const TrayCommand&) const = default;
};

struct TrayItem
{
    std::string text;                   // Empty for a line between two groups.
    std::optional<TrayCommand> command; // Without this or a submenu, it cannot be picked.
    bool checked{};
    std::vector<TrayItem> submenu;
};

// In use, and not about to be disconnected.
[[nodiscard]] bool IsConnected(const sessions::ControllerView& controller);
// Whether to play sound in its headphones, now or once it connects.
[[nodiscard]] bool WantsSound(const sessions::ControllerView& controller);
[[nodiscard]] bool HasLowBattery(const sessions::ControllerView& controller);
[[nodiscard]] std::string_view DescribeState(const sessions::ControllerView& controller);

[[nodiscard]] std::vector<TrayItem> MakeTrayMenu(
    const sessions::ControllerManager::Overview& overview, bool startsWithWindows);

enum class TrayColour : std::uint8_t
{
    Grey,  // Nothing is in use.
    Amber, // Waiting or connecting.
    Green, // Connected.
    Red,   // A low battery or a problem.
};

[[nodiscard]] TrayColour ChooseTrayColour(const sessions::ControllerManager::Overview& overview);
// Shown while the mouse is over the icon. Windows cuts it off after 127 characters.
[[nodiscard]] std::string MakeTooltip(const sessions::ControllerManager::Overview& overview);

} // namespace switch2::tray
