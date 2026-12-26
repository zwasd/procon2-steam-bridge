#include "tray_panel.h"

#include "panel_layout.h"
#include "tray_menu.h"
#include "tray_picture.h"

#include <windows.h>

#include <d2d1.h>
#include <dwmapi.h>
#include <dwrite.h>
#include <unknwn.h>
#include <windowsx.h>

#include <commctrl.h>

#include <winrt/base.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

namespace switch2::emulation
{
namespace
{

constexpr const wchar_t* kPanelClass = L"Switch2WindowsPanel";
constexpr const wchar_t* kPanelProperty = L"Switch2WindowsPanel"; // The window's Impl object.
constexpr float kUnitsPerInch = 96.0F;
constexpr UINT_PTR kMoveTimerId = 1;
constexpr UINT kMoveMilliseconds = 15;
constexpr UINT_PTR kTextBoxId = 1;
constexpr float kTextSize = 14.0F;
constexpr WPARAM kMaximumCharacters = 30; // Always fits in kMaximumNameLength.
constexpr ULONGLONG kReopenMilliseconds = 300;
constexpr float kBatteryWidth = 68.0F; // With its percentage.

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

D2D1_COLOR_F FromRgb(std::uint32_t rgb)
{
    return D2D1::ColorF(rgb);
}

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

// Follows the user's choice in Windows.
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

const char* BatterySymbol(const PanelBattery& battery)
{
    static constexpr std::array<const char*, 11> kLevels{"\uE850", "\uE851", "\uE852", "\uE853",
                                                         "\uE854", "\uE855", "\uE856", "\uE857",
                                                         "\uE858", "\uE859", "\uE83F"};
    static constexpr std::array<const char*, 11> kCharging{"\uE85A", "\uE85B", "\uE85C", "\uE85D",
                                                           "\uE85E", "\uE85F", "\uE860", "\uE861",
                                                           "\uE862", "\uE83E", "\uEA93"};
    const std::size_t level = std::min((battery.percent + 5U) / 10U, 10U);
    return battery.charging ? kCharging.at(level) : kLevels.at(level);
}

const char* ButtonSymbol(PanelPart part)
{
    switch (part)
    {
    case PanelPart::BackButton:
        return "\uE72B";
    case PanelPart::RefreshButton:
        return "\uE72C";
    case PanelPart::StopButton:
        return "\uE71A";
    case PanelPart::EditButton:
        return "\uE70F";
    case PanelPart::DeleteButton:
        return "\uE74D";
    default:
        return "";
    }
}

// The text box is a window of its own, so that the clipboard and other keyboards work as usual. The
// panel gets the keys that a text box with one line has no use for.
// Windows chooses the parameters. NOLINTNEXTLINE(readability-function-size)
LRESULT CALLBACK HandleTextBox(HWND box, UINT message, WPARAM first, LPARAM second, UINT_PTR /*id*/,
                               DWORD_PTR /*data*/) noexcept
{
    const bool isForPanel = first == VK_RETURN || first == VK_ESCAPE || first == VK_TAB;
    if (message == WM_KEYDOWN && isForPanel)
    {
        PostMessageW(GetParent(box), WM_KEYDOWN, first, second);
        return 0;
    }
    if (message == WM_CHAR && isForPanel)
    {
        return 0; // The same key again. It would only beep.
    }
    return DefSubclassProc(box, message, first, second);
}

D2D1_RECT_F ToRect(const PanelRect& place)
{
    return D2D1::RectF(place.left, place.top, place.right, place.bottom);
}

HWND CreatePanelWindow(HINSTANCE program, WNDPROC procedure)
{
    WNDCLASSW information{};
    information.lpfnWndProc = procedure;
    information.hInstance = program;
    information.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    information.lpszClassName = kPanelClass;
    RegisterClassW(&information);
    return CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kPanelClass, L"Switch2Windows",
                           WS_POPUP | WS_CLIPCHILDREN, 0, 0, 1, 1, nullptr, nullptr, program,
                           nullptr);
}

} // namespace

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
    Impl(HINSTANCE program, std::function<void(const TrayCommand&)> runCommand)
        : run(std::move(runCommand)), window(CreatePanelWindow(program, HandleMessage))
    {
        winrt::check_pointer(window);
        winrt::check_bool(SetPropW(window, kPanelProperty, this));
        // Without it, the corners are square.
        const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUND;
        DwmSetWindowAttribute(window, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
        winrt::check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.put()));
        winrt::com_ptr<::IUnknown> unknown;
        winrt::check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
                                                 __uuidof(IDWriteFactory), unknown.put()));
        writer = unknown.as<IDWriteFactory>();
        titleFont = MakeFont(kTextSize, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        CutOff(titleFont.get());
        textFont = MakeFont(kTextSize, DWRITE_FONT_WEIGHT_NORMAL);
        nameFont = MakeFont(kTextSize, DWRITE_FONT_WEIGHT_NORMAL);
        CutOff(nameFont.get());
        smallFont = MakeFont(12.0F, DWRITE_FONT_WEIGHT_NORMAL);
        headingFont = MakeFont(12.0F, DWRITE_FONT_WEIGHT_BOLD);
        iconFont = MakeFont(14.0F, DWRITE_FONT_WEIGHT_NORMAL, L"Segoe Fluent Icons");
    }
    ~Impl()
    {
        RemovePropW(window, kPanelProperty);
        DestroyWindow(window);
    }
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

LRESULT CALLBACK TrayPanel::Impl::HandleMessage(HWND window, UINT message, WPARAM first,
                                                LPARAM second) noexcept
{
    // An exception must not reach Windows. They are not all of type std::exception.
    try
    {
        if (auto* const panel = static_cast<Impl*>(GetPropW(window, kPanelProperty));
            panel != nullptr)
        {
            if (const auto result = panel->Handle(message, first, second); result)
            {
                return *result;
            }
        }
    }
    catch (...)
    {
        PostQuitMessage(1); // RunTray reports it, and disconnects the controllers.
        return 0;
    }
    return DefWindowProcW(window, message, first, second);
}

winrt::com_ptr<IDWriteTextFormat> TrayPanel::Impl::MakeFont(float size, DWRITE_FONT_WEIGHT weight,
                                                            const wchar_t* family) const
{
    winrt::com_ptr<IDWriteTextFormat> font;
    winrt::check_hresult(writer->CreateTextFormat(family, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                                  DWRITE_FONT_STRETCH_NORMAL, size, L"",
                                                  font.put()));
    winrt::check_hresult(font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER));
    return font;
}

void TrayPanel::Impl::CutOff(IDWriteTextFormat* font) const
{
    winrt::com_ptr<IDWriteInlineObject> dots;
    winrt::check_hresult(writer->CreateEllipsisTrimmingSign(font, dots.put()));
    const DWRITE_TRIMMING trimming{.granularity = DWRITE_TRIMMING_GRANULARITY_CHARACTER};
    winrt::check_hresult(font->SetTrimming(&trimming, dots.get()));
    winrt::check_hresult(font->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP));
}

const PanelItem* TrayPanel::Impl::FindPart(PanelPart part) const
{
    const auto found = std::ranges::find(content.items, part, &PanelItem::part);
    return found == content.items.end() ? nullptr : &*found;
}

void TrayPanel::Impl::RemoveTextBox()
{
    if (textBox == nullptr)
    {
        return;
    }
    if (GetFocus() == textBox)
    {
        SetFocus(window);
    }
    if (focus == textBoxOwner)
    {
        focus.reset();
    }
    textBoxOwner.reset();
    DestroyWindow(std::exchange(textBox, nullptr));
}

void TrayPanel::Impl::UpdateTextBox()
{
    const auto* const item = FindPart(PanelPart::TextBox);
    if (item == nullptr || item->command != textBoxOwner)
    {
        RemoveTextBox();
    }
    if (item == nullptr)
    {
        return;
    }
    const float scale = Scale();
    const auto pixels = [scale](float units) {
        return static_cast<int>(std::lround(units * scale));
    };
    const bool isNew = textBox == nullptr;
    if (isNew)
    {
        textBox = CreateWindowExW(0, L"EDIT", winrt::to_hstring(item->text).c_str(),
                                  WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, window, nullptr,
                                  GetModuleHandleW(nullptr), nullptr);
        winrt::check_pointer(textBox);
        winrt::check_bool(SetWindowSubclass(textBox, HandleTextBox, kTextBoxId, 0));
        textBoxOwner = item->command;
        textBoxFont.reset(CreateFontW(-pixels(kTextSize), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI"));
        SendMessageW(textBox, WM_SETFONT, std::bit_cast<WPARAM>(textBoxFont.get()), FALSE);
        SendMessageW(textBox, EM_SETLIMITTEXT, kMaximumCharacters, 0);
    }
    // Inside the frame that Draw makes.
    const auto& place = item->place;
    SetWindowPos(textBox, nullptr, pixels(place.left + 8.0F), pixels(place.top + 3.0F),
                 pixels(place.right - place.left - 16.0F), pixels(place.bottom - place.top - 6.0F),
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    if (isNew)
    {
        SetFocus(textBox);
        SendMessageW(textBox, EM_SETSEL, 0, -1);
        focus = textBoxOwner;
    }
}

LRESULT TrayPanel::Impl::ColourTextBox(HDC context)
{
    SetTextColor(context, ToColorRef(theme.text));
    SetBkColor(context, ToColorRef(theme.control));
    textBoxBrush.reset(CreateSolidBrush(ToColorRef(theme.control)));
    return std::bit_cast<LRESULT>(textBoxBrush.get());
}

void TrayPanel::Impl::UpdateMovement()
{
    const bool wanted =
        IsWindowVisible(window) != FALSE && FindPart(PanelPart::Progress) != nullptr;
    if (wanted && !moves)
    {
        moves = SetTimer(window, kMoveTimerId, kMoveMilliseconds, nullptr) != 0;
    }
    else if (!wanted && moves)
    {
        KillTimer(window, kMoveTimerId);
        moves = false;
    }
}

// Next to the taskbar, as close to the icon as the screen allows.
void TrayPanel::Impl::Place() const
{
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromPoint(icon, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT& area = monitor.rcWork;
    // First to that screen, because each can have its own scale.
    SetWindowPos(window, nullptr, area.left, area.top, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    const float scale = Scale();
    const int width = static_cast<int>(std::lround(kPanelWidth * scale));
    const int height = static_cast<int>(std::lround(content.height * scale));
    const int margin = static_cast<int>(std::lround(12.0F * scale));
    const int left = std::max<int>(std::min<int>(icon.x - (width / 2), area.right - width - margin),
                                   area.left + margin);
    const bool isLow = icon.y > (area.top + area.bottom) / 2;
    const int top = isLow ? std::max<int>(area.bottom - height - margin, area.top)
                          : static_cast<int>(area.top) + margin;
    SetWindowPos(window, HWND_TOPMOST, left, top, width, height, SWP_NOACTIVATE);
}

void TrayPanel::Impl::Close()
{
    if (IsWindowVisible(window) != FALSE)
    {
        closedAt = GetTickCount64();
        ShowWindow(window, SW_HIDE);
    }
    pressed.reset();
    RemoveTextBox(); // Without saving it.
    focus.reset();
    UpdateMovement();
    mouseX = -1.0F;
    mouseY = -1.0F;
}

std::optional<LRESULT> TrayPanel::Impl::Handle(UINT message, WPARAM first, LPARAM second)
{
    switch (message)
    {
    case WM_PAINT:
        Paint();
        return 0;
    case WM_ERASEBKGND:
        return 1; // Paint covers everything, so this would only flicker.
    case WM_SIZE:
        if (target)
        {
            target->Resize(D2D1::SizeU(LOWORD(second), HIWORD(second)));
        }
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(first) == WA_INACTIVE)
        {
            Close();
        }
        return 0;
    case WM_CLOSE:
        Close();
        return 0;
    case WM_KEYDOWN:
        HandleKey(first);
        return 0;
    case WM_TIMER:
        if (first == kMoveTimerId)
        {
            Redraw();
            return 0;
        }
        return std::nullopt;
    case WM_CTLCOLOREDIT:
        return ColourTextBox(std::bit_cast<HDC>(first));
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
        HandleMouse(message, static_cast<float>(GET_X_LPARAM(second)) / Scale(),
                    static_cast<float>(GET_Y_LPARAM(second)) / Scale());
        return 0;
    case WM_MOUSELEAVE:
        mouseX = -1.0F;
        mouseY = -1.0F;
        Redraw();
        return 0;
    default:
        return std::nullopt;
    }
}

void TrayPanel::Impl::Slide(const PanelItem& slider, unsigned value) const
{
    if (slider.command && value != slider.value)
    {
        auto command = *slider.command;
        command.volume = value;
        run(command);
    }
}

void TrayPanel::Impl::HandleMouse(UINT message, float x, float y)
{
    mouseX = x;
    mouseY = y;
    const auto* const under = FindControl(content, x, y);
    if (message == WM_MOUSEMOVE)
    {
        TRACKMOUSEEVENT leave{};
        leave.cbSize = sizeof(leave);
        leave.dwFlags = TME_LEAVE;
        leave.hwndTrack = window;
        TrackMouseEvent(&leave);
    }
    else if (message == WM_LBUTTONDOWN)
    {
        focus.reset();
        pressed = under != nullptr ? under->command : std::nullopt;
        SetCapture(window); // Also hears the button if the mouse has left.
    }
    // Copies, because running a command can replace the content.
    const auto held = pressed ? FindControl(content, *pressed) : nullptr;
    if (held != nullptr && held->part == PanelPart::Slider)
    {
        const PanelItem slider = *held;
        Slide(slider, SliderValueAt(slider, x));
    }
    if (message == WM_LBUTTONUP)
    {
        ReleaseCapture();
        const auto command = std::exchange(pressed, std::nullopt);
        if (command && command->action != TrayAction::SetVolume && under != nullptr &&
            under->command == command)
        {
            run(*command);
        }
    }
    Redraw();
}

// Answers no to a question, or closes the panel.
void TrayPanel::Impl::Leave()
{
    const auto cancel = std::ranges::find_if(content.items, [](const PanelItem& item) {
        return item.command && item.command->action == TrayAction::Cancel;
    });
    if (cancel == content.items.end() || !cancel->command)
    {
        Close();
        return;
    }
    const auto command = *cancel->command; // Running it replaces the content.
    run(command);
}

void TrayPanel::Impl::PickFocused()
{
    const auto* const item = focus ? FindControl(content, *focus) : nullptr;
    if (item == nullptr || !item->command || item->part == PanelPart::Slider)
    {
        return;
    }
    auto command = *item->command;
    if (item->part == PanelPart::TextBox)
    {
        command.action = TrayAction::Rename;
    }
    run(command);
}

void TrayPanel::Impl::HandleKey(WPARAM key)
{
    if (textBox != nullptr && GetFocus() == textBox)
    {
        focus = textBoxOwner; // A click may have chosen it.
    }
    const auto* const item = focus ? FindControl(content, *focus) : nullptr;
    const bool isSlider = item != nullptr && item->part == PanelPart::Slider;
    switch (key)
    {
    case VK_ESCAPE:
        Leave();
        return;
    case VK_TAB:
        focus = NextControl(content, focus, GetKeyState(VK_SHIFT) >= 0);
        break;
    case VK_DOWN:
    case VK_UP:
        focus = NextControl(content, focus, key == VK_DOWN);
        break;
    case VK_LEFT:
    case VK_RIGHT:
        if (isSlider)
        {
            const PanelItem slider = *item; // Running the command can replace the content.
            Slide(slider, key == VK_RIGHT ? std::min(slider.value + 1, slider.maximum)
                                          : slider.value - std::min(slider.value, 1U));
        }
        break;
    case VK_RETURN:
    case VK_SPACE:
        PickFocused();
        break;
    default:
        return;
    }
    if (textBox != nullptr)
    {
        SetFocus(focus == textBoxOwner ? textBox : window);
    }
    Redraw();
}

ID2D1Brush* TrayPanel::Impl::Brush(const D2D1_COLOR_F& colour) const
{
    brush->SetColor(colour);
    return brush.get();
}

void TrayPanel::Impl::DrawLabel(const PanelItem& item, IDWriteTextFormat* font,
                                const D2D1_COLOR_F& colour, bool centred) const
{
    const auto text = winrt::to_hstring(item.text);
    winrt::check_hresult(font->SetTextAlignment(centred ? DWRITE_TEXT_ALIGNMENT_CENTER
                                                        : DWRITE_TEXT_ALIGNMENT_LEADING));
    target->DrawText(text.c_str(), text.size(), font, ToRect(item.place), Brush(colour),
                     D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void TrayPanel::Impl::DrawHover(const PanelItem& item) const
{
    if (item.place.Contains(mouseX, mouseY))
    {
        target->FillRoundedRectangle(D2D1::RoundedRect(ToRect(item.place), 4.0F, 4.0F),
                                     Brush(theme.hover));
    }
}

void TrayPanel::Impl::DrawIcon(const PanelItem& item) const
{
    if (item.command)
    {
        DrawHover(item);
    }
    auto picture = item;
    picture.text = ButtonSymbol(item.part);
    DrawLabel(picture, iconFont.get(), item.command ? theme.text : theme.faint, true);
}

void TrayPanel::Impl::DrawFrame(const PanelItem& item, const D2D1_COLOR_F& inside,
                                const D2D1_COLOR_F& edge) const
{
    const auto frame = D2D1::RoundedRect(ToRect(item.place), 4.0F, 4.0F);
    target->FillRoundedRectangle(frame, Brush(inside));
    target->DrawRoundedRectangle(frame, Brush(edge));
}

void TrayPanel::Impl::DrawProgress(const PanelItem& item) const
{
    auto part = item.place;
    // Also with animations turned off in Windows, because it shows that the search still runs.
    if (moves)
    {
        const auto [left, right] = MovingPartOf(item, std::chrono::milliseconds(GetTickCount64()));
        part.left = left;
        part.right = right;
    }
    target->FillRectangle(ToRect(part), Brush(theme.accent));
}

void TrayPanel::Impl::DrawBattery(const PanelBattery& battery, const PanelRect& row) const
{
    const auto& colour = battery.low ? theme.warning : theme.text;
    PanelItem label{.place = {.left = row.right - kBatteryWidth,
                              .top = row.top,
                              .right = row.right - 40.0F,
                              .bottom = row.bottom},
                    .text = BatterySymbol(battery)};
    DrawLabel(label, iconFont.get(), colour, true);
    label.place.left = label.place.right;
    label.place.right = row.right - 4.0F;
    label.text = std::format("{}%", battery.percent);
    DrawLabel(label, smallFont.get(), colour, true);
}

float TrayPanel::Impl::WidthOf(const std::string& text, IDWriteTextFormat* font) const
{
    const auto wide = winrt::to_hstring(text);
    winrt::com_ptr<IDWriteTextLayout> layout;
    winrt::check_hresult(
        writer->CreateTextLayout(wide.c_str(), wide.size(), font, kPanelWidth, 0.0F, layout.put()));
    DWRITE_TEXT_METRICS metrics{};
    winrt::check_hresult(layout->GetMetrics(&metrics));
    return metrics.width;
}

void TrayPanel::Impl::DrawRow(const PanelItem& item) const
{
    if (item.command)
    {
        DrawHover(item);
    }
    const auto& place = item.place;
    const float middle = (place.top + place.bottom) / 2.0F;
    target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(place.left + 14.0F, middle), 5.0F, 5.0F),
                        Brush(FromRgb(ToRgb(item.colour))));
    if (item.battery)
    {
        DrawBattery(*item.battery, place);
    }
    constexpr float kNameHeight = 19.0F;
    constexpr float kLineHeight = 15.0F;
    const float height = kNameHeight + (item.addressLine.empty() ? 0.0F : kLineHeight) +
                         (item.detail.empty() ? 0.0F : kLineHeight);
    const float top = middle - (height / 2.0F);
    PanelItem line{.place = {.left = place.left + 30.0F,
                             .top = top,
                             .right = place.right - (item.battery ? kBatteryWidth : 4.0F),
                             .bottom = top + kNameHeight},
                   .text = item.text};
    DrawLabel(line, nameFont.get(), theme.text);
    if (!item.note.empty())
    {
        auto note = line;
        note.text = item.note;
        note.place.left += WidthOf(item.text, nameFont.get()) + 6.0F;
        DrawLabel(note, smallFont.get(), theme.faint);
    }
    const auto drawNext = [&](const std::string& text, const D2D1_COLOR_F& colour) {
        if (!text.empty())
        {
            line.place.top = line.place.bottom;
            line.place.bottom += kLineHeight;
            line.text = text;
            DrawLabel(line, smallFont.get(), colour);
        }
    };
    drawNext(item.addressLine, theme.faint);
    drawNext(item.detail, item.on ? theme.warning : theme.faint);
}

void TrayPanel::Impl::DrawSwitch(const PanelItem& item) const
{
    DrawLabel(item, textFont.get(), theme.text);
    const float middle = (item.place.top + item.place.bottom) / 2.0F;
    const auto frame = D2D1::RoundedRect(
        D2D1::RectF(item.place.right - 40.0F, middle - 10.0F, item.place.right, middle + 10.0F),
        10.0F, 10.0F);
    if (item.on)
    {
        target->FillRoundedRectangle(frame, Brush(theme.accent));
    }
    else
    {
        target->DrawRoundedRectangle(frame, Brush(theme.faint));
    }
    const float x = item.on ? item.place.right - 10.0F : item.place.right - 30.0F;
    target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, middle), 6.0F, 6.0F),
                        Brush(item.on ? theme.onAccent : theme.faint));
}

void TrayPanel::Impl::DrawSlider(const PanelItem& item) const
{
    const auto [left, right] = RangeOf(item);
    const float middle = (item.place.top + item.place.bottom) / 2.0F;
    const float part = item.maximum == 0
                           ? 0.0F
                           : static_cast<float>(item.value) / static_cast<float>(item.maximum);
    const float knob = left + (part * (right - left));
    target->DrawLine(D2D1::Point2F(left, middle), D2D1::Point2F(right, middle), Brush(theme.faint),
                     3.0F);
    target->DrawLine(D2D1::Point2F(left, middle), D2D1::Point2F(knob, middle), Brush(theme.accent),
                     3.0F);
    target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(knob, middle), 8.0F, 8.0F),
                        Brush(theme.accent));
}

void TrayPanel::Impl::DrawFocus(const PanelItem& item) const
{
    const auto& place = item.place;
    target->DrawRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(place.left - 3.0F, place.top - 1.0F, place.right + 3.0F,
                                      place.bottom + 1.0F),
                          5.0F, 5.0F),
        Brush(theme.text), 2.0F);
}

void TrayPanel::Impl::DrawPlainText(const PanelItem& item) const
{
    switch (item.part)
    {
    case PanelPart::Title:
        DrawLabel(item, titleFont.get(), theme.text);
        break;
    case PanelPart::Name:
        DrawLabel(item, nameFont.get(), theme.text);
        break;
    case PanelPart::CentredText:
        DrawLabel(item, textFont.get(), theme.faint, true);
        break;
    case PanelPart::Heading:
        DrawLabel(item, headingFont.get(), theme.text);
        break;
    case PanelPart::FaintText:
        DrawLabel(item, smallFont.get(), theme.faint);
        break;
    case PanelPart::Warning:
        DrawLabel(item, smallFont.get(), theme.warning);
        break;
    default:
        DrawLabel(item, textFont.get(), theme.text);
        break;
    }
}

void TrayPanel::Impl::Draw(const PanelItem& item) const
{
    switch (item.part)
    {
    case PanelPart::Title:
    case PanelPart::Text:
    case PanelPart::CentredText:
    case PanelPart::FaintText:
    case PanelPart::Heading:
    case PanelPart::Warning:
    case PanelPart::Name:
        DrawPlainText(item);
        break;
    case PanelPart::Row:
        DrawRow(item);
        break;
    case PanelPart::Progress:
        DrawProgress(item);
        break;
    case PanelPart::TextBox:
        DrawFrame(item, theme.control, theme.accent);
        break;
    case PanelPart::BackButton:
    case PanelPart::RefreshButton:
    case PanelPart::StopButton:
    case PanelPart::EditButton:
    case PanelPart::DeleteButton:
        DrawIcon(item);
        break;
    case PanelPart::SmallButton:
        DrawHover(item);
        DrawLabel(item, smallFont.get(), theme.text, true);
        break;
    case PanelPart::Line:
        target->FillRectangle(ToRect(item.place), Brush(theme.control));
        break;
    case PanelPart::Button: {
        const bool isUnder = item.place.Contains(mouseX, mouseY);
        DrawFrame(item, isUnder ? theme.hover : theme.control, isUnder ? theme.faint : theme.hover);
        DrawLabel(item, textFont.get(), theme.text, true);
        break;
    }
    case PanelPart::Switch:
        DrawSwitch(item);
        break;
    case PanelPart::Slider:
        DrawSlider(item);
        break;
    }
    // The text box has a cursor instead.
    if (focus && item.part != PanelPart::TextBox && &item == FindControl(content, *focus))
    {
        DrawFocus(item);
    }
}

void TrayPanel::Impl::Paint()
{
    PAINTSTRUCT paint{};
    BeginPaint(window, &paint);
    try
    {
        if (!target)
        {
            RECT size{};
            GetClientRect(window, &size);
            winrt::check_hresult(factory->CreateHwndRenderTarget(
                D2D1::RenderTargetProperties(),
                D2D1::HwndRenderTargetProperties(
                    window,
                    D2D1::SizeU(static_cast<UINT32>(size.right), static_cast<UINT32>(size.bottom))),
                target.put()));
            winrt::check_hresult(
                target->CreateSolidColorBrush(D2D1::ColorF(0.0F, 0.0F, 0.0F), brush.put()));
        }
        const auto dpi = static_cast<float>(GetDpiForWindow(window));
        target->SetDpi(dpi, dpi);
        target->BeginDraw();
        target->Clear(theme.background);
        for (const auto& item : content.items)
        {
            Draw(item);
        }
        winrt::check_hresult(target->EndDraw());
    }
    catch (const winrt::hresult_error&)
    {
        // The next update draws it again, with new objects.
        brush = nullptr;
        target = nullptr;
    }
    EndPaint(window, &paint);
}

TrayPanel::TrayPanel(HINSTANCE program, std::function<void(const TrayCommand&)> run)
    : impl_(std::make_unique<Impl>(program, std::move(run)))
{
}

TrayPanel::~TrayPanel() = default;

void TrayPanel::Open(POINT icon, PanelContent content)
{
    impl_->theme = CurrentTheme();
    const BOOL dark = impl_->theme.dark ? TRUE : FALSE;
    DwmSetWindowAttribute(impl_->window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    impl_->icon = icon;
    impl_->content = std::move(content);
    impl_->Place();
    impl_->Redraw();
    ShowWindow(impl_->window, SW_SHOW);
    SetForegroundWindow(impl_->window);
    impl_->UpdateTextBox();
    impl_->UpdateMovement();
}

void TrayPanel::Close()
{
    impl_->Close();
}

bool TrayPanel::IsOpen() const
{
    return IsWindowVisible(impl_->window) != FALSE;
}

bool TrayPanel::HasJustClosed() const
{
    return impl_->closedAt != 0 && GetTickCount64() - impl_->closedAt < kReopenMilliseconds;
}

void TrayPanel::Update(PanelContent content)
{
    if (!IsOpen() || content == impl_->content)
    {
        return;
    }
    const bool resized = content.height != impl_->content.height;
    impl_->content = std::move(content);
    if (resized)
    {
        impl_->Place();
    }
    impl_->UpdateTextBox();
    impl_->UpdateMovement();
    impl_->Redraw();
}

std::string TrayPanel::EnteredText() const
{
    if (impl_->textBox == nullptr)
    {
        return {};
    }
    std::wstring text(kMaximumCharacters + 1, L'\0'); // With room for the end mark.
    const int length = GetWindowTextW(impl_->textBox, text.data(), static_cast<int>(text.size()));
    text.resize(static_cast<std::size_t>(length));
    return winrt::to_string(text);
}

} // namespace switch2::emulation
