#include "notification.h"

#include <winrt/base.h>

#include <algorithm>
#include <span>
#include <string_view>

namespace switch2::emulation
{
void CopyText(std::string_view text, std::span<wchar_t> target)
{
    const auto wide = winrt::to_hstring(text);
    const auto shortened = std::wstring_view(wide).substr(0, target.size() - 1);
    *std::ranges::copy(shortened, target.begin()).out = L'\0';
}

} // namespace switch2::emulation
