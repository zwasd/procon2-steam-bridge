#pragma once

#include <windows.h>

#include <d2d1.h>

#include <cstdint>

namespace switch2::tray
{

// The panel's colours.
struct Theme
{
    D2D1_COLOR_F background{};
    D2D1_COLOR_F text{};
    D2D1_COLOR_F faint{};
    D2D1_COLOR_F warning{};
    D2D1_COLOR_F control{};
    D2D1_COLOR_F hover{};
    D2D1_COLOR_F accent{};
    D2D1_COLOR_F onAccent{};
    bool dark{};
};

[[nodiscard]] D2D1_COLOR_F FromRgb(std::uint32_t rgb);
[[nodiscard]] COLORREF ToColorRef(const D2D1_COLOR_F& colour);

// Follows the user's choice in Windows.
[[nodiscard]] Theme CurrentTheme();

} // namespace switch2::tray
