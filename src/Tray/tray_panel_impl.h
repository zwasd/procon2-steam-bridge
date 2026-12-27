#pragma once

// Only for the tray_panel files, which share this class.

#include "panel_layout.h"
#include "panel_theme.h"
#include "tray_menu.h"
#include "tray_panel.h"

#include <windows.h>

#include <d2d1.h>
#include <dwrite.h>

#include <winrt/base.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>

namespace switch2::tray
{

inline constexpr float kTextSize = 14.0F;
inline constexpr WPARAM kMaximumCharacters = 30; // Always fits in kMaximumNameLength.
inline constexpr UINT_PTR kMoveTimerId = 1;
inline constexpr float kUnitsPerInch = 96.0F;

struct GdiDeleter
{
    void operator()(HGDIOBJ object) const
    {
        DeleteObject(object);
    }
};
using Font = std::unique_ptr<std::remove_pointer_t<HFONT>, GdiDeleter>;
using SolidBrush = std::unique_ptr<std::remove_pointer_t<HBRUSH>, GdiDeleter>;

struct TrayPanel::Impl
{
    Impl(HINSTANCE program, std::function<void(const TrayCommand&)> runCommand);
    ~Impl();
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    Impl(Impl&&) = delete;
    Impl& operator=(Impl&&) = delete;

    [[nodiscard]] winrt::com_ptr<IDWriteTextFormat> MakeFont(
        float size, DWRITE_FONT_WEIGHT weight, const wchar_t* family = L"Segoe UI") const;
    // Shows ... at the end of a text that is too long, instead of a second line.
    void CutOff(IDWriteTextFormat* font) const;
    [[nodiscard]] float Scale() const
    {
        return static_cast<float>(GetDpiForWindow(window)) / kUnitsPerInch;
    }

    void Place() const;
    void Close();
    // Call these whenever the content has changed.
    void UpdateTextBox();
    void UpdateMovement();
    void RemoveTextBox();
    [[nodiscard]] LRESULT ColourTextBox(HDC context);
    [[nodiscard]] const PanelItem* FindPart(PanelPart part) const;
    void Redraw() const
    {
        InvalidateRect(window, nullptr, FALSE);
    }

    static LRESULT CALLBACK HandleMessage(HWND window, UINT message, WPARAM first,
                                          LPARAM second) noexcept;
    // Nothing if Windows should handle the message itself.
    [[nodiscard]] std::optional<LRESULT> Handle(UINT message, WPARAM first, LPARAM second);
    void HandleMouse(UINT message, float x, float y);
    void HandleKey(WPARAM key);
    void PickFocused();
    void Leave();
    void Slide(const PanelItem& slider, unsigned value) const;

    void Paint();
    void Draw(const PanelItem& item) const;
    void DrawLabel(const PanelItem& item, IDWriteTextFormat* font, const D2D1_COLOR_F& colour,
                   bool centred = false) const;
    [[nodiscard]] float WidthOf(const std::string& text, IDWriteTextFormat* font) const;
    void DrawRow(const PanelItem& item) const;
    void DrawBattery(const PanelBattery& battery, const PanelRect& row) const;
    void DrawProgress(const PanelItem& item) const;
    void DrawFrame(const PanelItem& item, const D2D1_COLOR_F& inside,
                   const D2D1_COLOR_F& edge) const;
    // For controls without a frame of their own.
    void DrawHover(const PanelItem& item) const;
    void DrawIcon(const PanelItem& item) const;
    void DrawFocus(const PanelItem& item) const;
    void DrawPlainText(const PanelItem& item) const;
    void DrawSwitch(const PanelItem& item) const;
    void DrawSlider(const PanelItem& item) const;
    [[nodiscard]] ID2D1Brush* Brush(const D2D1_COLOR_F& colour) const;

    std::function<void(const TrayCommand&)> run;
    HWND window;
    PanelContent content;
    Theme theme;
    POINT icon{};
    ULONGLONG closedAt{};
    float mouseX{-1.0F}; // Outside, until the mouse moves over the panel.
    float mouseY{-1.0F};
    std::optional<TrayCommand> pressed; // By the mouse button.
    std::optional<TrayCommand> focus;   // Chosen with the keyboard.
    bool moves{};                       // Whether the timer runs.

    HWND textBox{};                          // Null if the content has none.
    std::optional<TrayCommand> textBoxOwner; // The command of its item.
    Font textBoxFont;
    SolidBrush textBoxBrush;

    winrt::com_ptr<ID2D1Factory> factory;
    winrt::com_ptr<IDWriteFactory> writer;
    winrt::com_ptr<IDWriteTextFormat> titleFont;
    winrt::com_ptr<IDWriteTextFormat> textFont;
    winrt::com_ptr<IDWriteTextFormat> nameFont;
    winrt::com_ptr<IDWriteTextFormat> smallFont;
    winrt::com_ptr<IDWriteTextFormat> headingFont;
    winrt::com_ptr<IDWriteTextFormat> iconFont;
    // These belong to the graphics card, and are made again if it is reset.
    winrt::com_ptr<ID2D1HwndRenderTarget> target;
    winrt::com_ptr<ID2D1SolidColorBrush> brush;
};

} // namespace switch2::tray
