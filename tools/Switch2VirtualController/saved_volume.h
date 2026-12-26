#pragma once

#include <expected>
#include <optional>
#include <string>
#include <string_view>

namespace switch2::emulation
{

// A whole number from 0 to `maximum`. Nothing for any other text, so that a damaged file cannot
// make the sound loud.
[[nodiscard]] std::optional<unsigned> ParseVolume(std::string_view text, unsigned maximum);

// These use volume.txt, see saved_file.h. The error is a message for the user.
[[nodiscard]] unsigned LoadVolume(unsigned maximum, unsigned otherwise);
[[nodiscard]] std::expected<void, std::string> SaveVolume(unsigned volume);

} // namespace switch2::emulation
