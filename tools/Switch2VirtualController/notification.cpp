#include "notification.h"

#include <windows.h>

#include <shellapi.h>

#include <winrt/base.h>

#include <algorithm>
#include <span>
#include <string_view>

namespace switch2::emulation
{
namespace
{

constexpr UINT kIconId = 1;

NOTIFYICONDATAW MakeIcon(HWND window)
{
    NOTIFYICONDATAW icon{};
    icon.cbSize = sizeof(icon);
    icon.hWnd = window;
    icon.uID = kIconId;
    return icon;
}

} // namespace

void CopyText(std::string_view text, std::span<wchar_t> target)
{
    const auto wide = winrt::to_hstring(text);
    const auto shortened = std::wstring_view(wide).substr(0, target.size() - 1);
    *std::ranges::copy(shortened, target.begin()).out = L'\0';
}

Notifier::~Notifier()
{
    if (window_ != nullptr)
    {
        auto icon = MakeIcon(window_);
        Shell_NotifyIconW(NIM_DELETE, &icon);
        DestroyWindow(window_);
    }
}

bool Notifier::Show(std::string_view title, std::string_view text)
{
    if (window_ == nullptr)
    {
        window_ = CreateWindowExW(0, L"STATIC", L"Switch2Windows", 0, 0, 0, 0, 0, HWND_MESSAGE,
                                  nullptr, nullptr, nullptr);
        if (window_ == nullptr)
        {
            return false;
        }
    }
    auto icon = MakeIcon(window_);
    icon.uFlags = NIF_ICON | NIF_TIP | NIF_INFO;
    icon.dwInfoFlags = NIIF_WARNING;
    icon.hIcon = LoadIconW(nullptr, IDI_WARNING);
    CopyText("Switch2Windows", icon.szTip);
    CopyText(title, icon.szInfoTitle);
    CopyText(text, icon.szInfo);
    // The icon is missing at first, and after Explorer restarted.
    return Shell_NotifyIconW(NIM_MODIFY, &icon) != FALSE ||
           Shell_NotifyIconW(NIM_ADD, &icon) != FALSE;
}

} // namespace switch2::emulation
