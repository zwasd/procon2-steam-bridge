#pragma once

#include "controller_manager.h"
#include "session_status.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace switch2::emulation
{

// What the tray icon shows. Nothing here uses Windows, so that it can be tested.

enum class TrayAction : std::uint8_t
{
    Toggle, // Connects or disconnects.
    ToggleSound,
    Delete,
    SetVolume,
    ToggleSearch,
    Quit,
};

struct TrayCommand
{
    TrayAction action{};
    unsigned number{};       // The controller, or the volume.
    std::uint64_t address{}; // The controller. Its number may be reused while the menu is open.

    bool operator==(const TrayCommand&) const = default;
};

struct TrayItem
{
    std::string text;                   // Empty for a line between two groups.
    std::optional<TrayCommand> command; // Without this or a submenu, it cannot be picked.
    bool checked{};
    std::vector<TrayItem> submenu;
};

[[nodiscard]] std::vector<TrayItem> MakeTrayMenu(const ControllerManager::Overview& overview);

enum class TrayColour : std::uint8_t
{
    Grey,  // Nothing is in use.
    Amber, // Waiting or connecting.
    Green, // Connected.
    Red,   // A low battery or a problem.
};

[[nodiscard]] TrayColour ChooseTrayColour(const ControllerManager::Overview& overview);
// Shown while the mouse is over the icon. Windows cuts it off after 127 characters.
[[nodiscard]] std::string MakeTooltip(const ControllerManager::Overview& overview);

// Notices what the user must do something about, since there is no window to show it.
class TrayNews
{
  public:
    // One message for each controller that has just started to wait, or lost its connection.
    [[nodiscard]] std::vector<std::string> Update(const ControllerManager::Overview& overview);

  private:
    std::map<std::uint64_t, SessionState> states_; // By address.
};

} // namespace switch2::emulation
