#pragma once

#include <windows.h>

#include <expected>
#include <string>

namespace switch2::emulation
{

// Shows the controllers as an icon next to the clock until the user picks Quit. Without a console,
// because Windows Terminal would not let a program hide it. The error is a message for the user.
[[nodiscard]] std::expected<void, std::string> RunTray(HINSTANCE program);

} // namespace switch2::emulation
