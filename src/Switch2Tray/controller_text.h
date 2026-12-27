#pragma once

#include "tray_menu.h"

#include "switch2/sessions/controller_list.h"

#include <string>
#include <string_view>

// What the menu and the panel both say about a controller, and do with it.
namespace switch2::tray
{

inline constexpr std::string_view kSoundLabel = "Play this PC's sound in its headphones";

// In use, and not about to be disconnected.
[[nodiscard]] bool IsConnected(const sessions::ControllerView& controller);
// For the user to make it connect, and not about to stop.
[[nodiscard]] bool IsWaiting(const sessions::ControllerView& controller);
// Whether to play sound in its headphones, now or once it connects.
[[nodiscard]] bool WantsSound(const sessions::ControllerView& controller);
[[nodiscard]] bool HasLowBattery(const sessions::ControllerView& controller);
[[nodiscard]] std::string_view DescribeState(const sessions::ControllerView& controller);
[[nodiscard]] std::string AddressTextOf(const sessions::ControllerView& controller);
// For the button that ends its session.
[[nodiscard]] std::string_view StopLabel(const sessions::ControllerView& controller);
[[nodiscard]] TrayCommand CommandFor(TrayAction action, const sessions::ControllerView& controller);

} // namespace switch2::tray
