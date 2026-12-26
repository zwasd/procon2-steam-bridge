#pragma once

#include <optional>
#include <string_view>

namespace switch2::emulation
{

// A whole number from 0 to `maximum`. Nothing for any other text, so that a damaged file cannot
// make the sound loud.
[[nodiscard]] std::optional<unsigned> ParseVolume(std::string_view text, unsigned maximum);

// The volume at first, for controllers without their own. It comes from volume.txt, see
// saved_file.h, where earlier versions kept one volume for all.
[[nodiscard]] unsigned LoadVolume(unsigned maximum, unsigned otherwise);

} // namespace switch2::emulation
