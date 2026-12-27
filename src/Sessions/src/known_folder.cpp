#include "known_folder.h"

#include <windows.h>

#include <shlobj_core.h>

#include <filesystem>
#include <memory>
#include <optional>

namespace switch2::sessions
{

std::optional<std::filesystem::path> FindKnownFolder(const KNOWNFOLDERID& id)
{
    PWSTR folder = nullptr;
    const HRESULT result = SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &folder);
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> owner(folder, CoTaskMemFree);
    if (FAILED(result))
    {
        return std::nullopt;
    }
    return folder;
}

} // namespace switch2::sessions
