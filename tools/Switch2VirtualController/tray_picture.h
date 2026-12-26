#pragma once

#include "tray_menu.h"

#include <cstdint>
#include <vector>

namespace switch2::emulation
{

// 0xRRGGBB. Clear on both a light and a dark background.
[[nodiscard]] std::uint32_t ToRgb(TrayColour colour);

// A small game controller, as `size` rows of `size` pixels from the top. Each pixel is 0xAARRGGBB.
[[nodiscard]] std::vector<std::uint32_t> DrawTrayPicture(TrayColour colour, unsigned size);

} // namespace switch2::emulation
