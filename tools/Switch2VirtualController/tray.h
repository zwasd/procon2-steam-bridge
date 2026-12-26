#pragma once

#include <windows.h>

#include <expected>
#include <string>

namespace switch2::emulation
{

inline constexpr const wchar_t* kTrayWindowClass = L"Switch2WindowsTray";
// Send this to the window above to open the panel.
inline constexpr UINT kOpenPanelMessage = WM_APP + 2;

// Shows the controllers as an icon next to the clock until the user picks Quit. Without a console,
// because Windows Terminal would not let a program hide it. The error is a message for the user.
[[nodiscard]] std::expected<void, std::string> RunTray(HINSTANCE program, bool openPanel);

} // namespace switch2::emulation
