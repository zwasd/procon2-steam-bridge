#include "tray_panel_impl.h"

#include "panel_layout.h"
#include "panel_theme.h"
#include "tray_menu.h"
#include "tray_panel.h"

#include <windows.h>

#include <commctrl.h>

#include <winrt/base.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <optional>
#include <utility>

// What the user does with the mouse, the keyboard and the text box.
namespace switch2::tray
{
namespace
{

constexpr UINT_PTR kTextBoxId = 1;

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

} // namespace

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

} // namespace switch2::tray
