#pragma once

#include <span>
#include <string_view>

namespace switch2::emulation
{

// Shortens the text if it is too long for one of Windows' fixed-size fields.
void CopyText(std::string_view text, std::span<wchar_t> target);

} // namespace switch2::emulation
