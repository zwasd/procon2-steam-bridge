#pragma once

#include <expected>
#include <optional>
#include <string>
#include <string_view>

namespace switch2::sessions
{

// Small text files in the ProCon2SteamBridge folder of the user's local application data. The
// errors say what went wrong, for the caller to put in a message.

// Nothing if there is no such file yet. Reads no more than 4096 bytes.
[[nodiscard]] std::expected<std::optional<std::string>, std::string> ReadSavedFile(
    std::wstring_view name);
// Replaces the old file only once the new one is complete.
[[nodiscard]] std::expected<void, std::string> WriteSavedFile(std::wstring_view name,
                                                              std::string_view text);

} // namespace switch2::sessions
