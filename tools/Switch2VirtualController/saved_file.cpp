#include "saved_file.h"

#include <windows.h>

#include <shlobj_core.h>

#include <cstddef>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace switch2::emulation
{
namespace
{

constexpr std::size_t kMaximumFileSize = 4096; // Far more than any of them needs.

std::expected<std::filesystem::path, std::string> Folder()
{
    PWSTR folder = nullptr;
    const HRESULT result =
        SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &folder);
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> owner(folder, CoTaskMemFree);
    if (FAILED(result))
    {
        return std::unexpected("the folder for it was not found");
    }
    return std::filesystem::path(folder) / L"Switch2Windows";
}

} // namespace

std::expected<std::optional<std::string>, std::string> ReadSavedFile(std::wstring_view name)
{
    const auto folder = Folder();
    if (!folder)
    {
        return std::unexpected(folder.error());
    }
    const auto path = *folder / name;
    std::error_code error;
    if (!std::filesystem::exists(path, error) && !error)
    {
        return std::nullopt;
    }
    std::ifstream file(path, std::ios::binary);
    std::string text(kMaximumFileSize, '\0');
    file.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (!file.is_open() || file.bad())
    {
        return std::unexpected("the file could not be read");
    }
    text.resize(static_cast<std::size_t>(file.gcount()));
    return text;
}

std::expected<void, std::string> WriteSavedFile(std::wstring_view name, std::string_view text)
{
    const auto folder = Folder();
    if (!folder)
    {
        return std::unexpected(folder.error());
    }
    std::error_code error;
    std::filesystem::create_directories(*folder, error);
    const auto path = *folder / name;
    auto unfinished = path;
    unfinished += L".new";
    {
        std::ofstream file(unfinished, std::ios::binary | std::ios::trunc);
        file << text;
        file.close();
        if (!file)
        {
            return std::unexpected("the file could not be written");
        }
    }
    std::filesystem::rename(unfinished, path, error);
    if (error)
    {
        return std::unexpected("the old file could not be replaced");
    }
    return {};
}

} // namespace switch2::emulation
