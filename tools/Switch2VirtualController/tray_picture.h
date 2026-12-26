#pragma once

#include "tray_menu.h"

#include <cstdint>
#include <vector>

namespace switch2::emulation
{

// A small game controller, as `size` rows of `size` pixels from the top. Each pixel is 0xAARRGGBB.
[[nodiscard]] std::vector<std::uint32_t> DrawTrayPicture(TrayColour colour, unsigned size);

} // namespace switch2::emulation
