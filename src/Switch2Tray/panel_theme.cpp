#include "panel_theme.h"

#include <windows.h>

#include <d2d1.h>
#include <dwmapi.h>

#include <cmath>
#include <cstdint>

namespace switch2::tray
{

D2D1_COLOR_F FromRgb(std::uint32_t rgb)
{
    return D2D1::ColorF(rgb);
}

namespace
{

D2D1_COLOR_F SystemColour(int index)
{
    const auto colour = GetSysColor(index);
    return D2D1::ColorF(static_cast<float>(GetRValue(colour)) / 255.0F,
                        static_cast<float>(GetGValue(colour)) / 255.0F,
                        static_cast<float>(GetBValue(colour)) / 255.0F);
}

bool UsesHighContrast()
{
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof(contrast);
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) != FALSE &&
           (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
}

// Light if Windows does not say.
bool UsesDarkMode()
{
    DWORD light = 1;
    DWORD bytes = sizeof(light);
    return RegGetValueW(HKEY_CURRENT_USER,
                        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                        L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light,
                        &bytes) == ERROR_SUCCESS &&
           light == 0;
}

D2D1_COLOR_F AccentColour()
{
    DWORD colour = 0;
    BOOL opaque = FALSE;
    if (FAILED(DwmGetColorizationColor(&colour, &opaque)))
    {
        return FromRgb(0x0067C0); // What Windows uses at first.
    }
    return FromRgb(colour & 0xFFFFFFU);
}

} // namespace

Theme CurrentTheme()
{
    if (UsesHighContrast())
    {
        return {.background = SystemColour(COLOR_WINDOW),
                .text = SystemColour(COLOR_WINDOWTEXT),
                .faint = SystemColour(COLOR_WINDOWTEXT),
                .warning = SystemColour(COLOR_WINDOWTEXT),
                .control = SystemColour(COLOR_WINDOW),
                .hover = SystemColour(COLOR_WINDOW),
                .accent = SystemColour(COLOR_HIGHLIGHT),
                .onAccent = SystemColour(COLOR_HIGHLIGHTTEXT)};
    }
    const bool dark = UsesDarkMode();
    const auto accent = AccentColour();
    // Black or white, whichever is easier to see on it.
    const float brightness = (0.299F * accent.r) + (0.587F * accent.g) + (0.114F * accent.b);
    const auto onAccent = FromRgb(brightness > 0.55F ? 0x000000 : 0xFFFFFF);
    if (dark)
    {
        return {.background = FromRgb(0x2B2B2B),
                .text = FromRgb(0xFFFFFF),
                .faint = FromRgb(0xB8B8B8),
                .warning = FromRgb(0xFFB84D),
                .control = FromRgb(0x3D3D3D),
                .hover = FromRgb(0x4A4A4A),
                .accent = accent,
                .onAccent = onAccent,
                .dark = true};
    }
    return {.background = FromRgb(0xF6F6F6),
            .text = FromRgb(0x1A1A1A),
            .faint = FromRgb(0x5C5C5C),
            .warning = FromRgb(0x9A4B00),
            .control = FromRgb(0xE4E4E4),
            .hover = FromRgb(0xD6D6D6),
            .accent = accent,
            .onAccent = onAccent};
}

COLORREF ToColorRef(const D2D1_COLOR_F& colour)
{
    const auto part = [](float value) { return static_cast<BYTE>(std::lround(value * 255.0F)); };
    return RGB(part(colour.r), part(colour.g), part(colour.b));
}

} // namespace switch2::tray
