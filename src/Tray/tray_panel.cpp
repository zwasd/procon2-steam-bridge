#include "tray_panel.h"

#include "panel_layout.h"
#include "panel_theme.h"
#include "tray_menu.h"
#include "tray_panel_impl.h"

#include <windows.h>

#include <d2d1.h>
#include <dwmapi.h>
#include <dwrite.h>
#include <unknwn.h>
#include <windowsx.h>

#include <winrt/base.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace switch2::tray
{
namespace
{

constexpr const wchar_t* kPanelClass = L"ProCon2SteamBridgePanel";
constexpr const wchar_t* kPanelProperty = L"ProCon2SteamBridgePanel"; // The window's Impl object.
constexpr UINT kMoveMilliseconds = 15;
constexpr ULONGLONG kReopenMilliseconds = 300;

HWND CreatePanelWindow(HINSTANCE program, WNDPROC procedure)
{
    WNDCLASSW information{};
    information.lpfnWndProc = procedure;
    information.hInstance = program;
    information.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    information.lpszClassName = kPanelClass;
    RegisterClassW(&information);
    return CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kPanelClass, L"ProCon2 Steam Bridge",
                           WS_POPUP | WS_CLIPCHILDREN, 0, 0, 1, 1, nullptr, nullptr, program,
                           nullptr);
}

} // namespace

TrayPanel::Impl::Impl(HINSTANCE program, std::function<void(const TrayCommand&)> runCommand)
    : run(std::move(runCommand)), window(CreatePanelWindow(program, HandleMessage))
{
    winrt::check_pointer(window);
    winrt::check_bool(SetPropW(window, kPanelProperty, this));
    // Without it, the corners are square.
    const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUND;
    DwmSetWindowAttribute(window, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
    winrt::check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.put()));
    winrt::com_ptr<::IUnknown> unknown;
    winrt::check_hresult(
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), unknown.put()));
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

TrayPanel::Impl::~Impl()
{
    RemovePropW(window, kPanelProperty);
    DestroyWindow(window);
}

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

const PanelItem* TrayPanel::Impl::FindPart(PanelPart part) const
{
    const auto found = std::ranges::find(content.items, part, &PanelItem::part);
    return found == content.items.end() ? nullptr : &*found;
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

} // namespace switch2::tray
