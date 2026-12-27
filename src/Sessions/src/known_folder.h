#pragma once

#include <windows.h>

#include <shtypes.h>

#include <filesystem>
#include <optional>

namespace switch2::sessions
{

// One of Windows' own folders, such as FOLDERID_ProgramFiles. Asked of Windows, not of an
// environment variable, which any program could have changed.
[[nodiscard]] std::optional<std::filesystem::path> FindKnownFolder(const KNOWNFOLDERID& id);

} // namespace switch2::sessions
