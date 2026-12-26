#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

namespace switch2::emulation
{

// Windows passes this when it starts the program at sign-in, so that nothing opens by itself.
inline constexpr std::wstring_view kSignInOption = L"--at-sign-in";

// The program is in quotes. Otherwise Windows could start another one, such as C:\Program.exe.
[[nodiscard]] std::wstring MakeStartupCommand(const std::filesystem::path& program);

// Whether Windows is told to start this very program when the user signs in. This only concerns the
// current user, so it needs no administrator rights. The user can still turn it off in Windows'
// own settings, which this does not notice.
[[nodiscard]] bool StartsWithWindows();
// The error is a message for the user.
[[nodiscard]] std::expected<void, std::string> SetStartsWithWindows(bool on);

} // namespace switch2::emulation
