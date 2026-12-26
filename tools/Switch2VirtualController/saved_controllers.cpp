#include "saved_controllers.h"

#include "selection.h"

#include "switch2/bluetooth/types.h"

#include <windows.h>

#include <shlobj_core.h>

#include <algorithm>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace switch2::emulation
{
namespace
{

constexpr std::size_t kMaximumFileSize = 4096; // Far more than nine lines need.

std::optional<SavedController> ParseLine(std::string_view line)
{
    if (line.ends_with('\r'))
    {
        line.remove_suffix(1);
    }
    if (line.size() < 3 || line[0] < '1' || line[0] > '9' || line[1] != ' ')
    {
        return std::nullopt;
    }
    const auto device = tools::ParseDeviceSelector(line.substr(2));
    if (!device || device->lastByteOnly || device->address == 0)
    {
        return std::nullopt;
    }
    return SavedController{.number = static_cast<unsigned>(line[0] - '0'),
                           .address = device->address};
}

std::expected<std::filesystem::path, std::string> FilePath()
{
    PWSTR folder = nullptr;
    const HRESULT result =
        SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &folder);
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> owner(folder, CoTaskMemFree);
    if (FAILED(result))
    {
        return std::unexpected("could not find the folder for saved controllers");
    }
    return std::filesystem::path(folder) / L"Switch2Windows" / L"controllers.txt";
}

} // namespace

std::vector<SavedController> ParseSavedControllers(std::string_view text)
{
    std::vector<SavedController> controllers;
    for (const auto part : std::views::split(text, '\n'))
    {
        const auto parsed = ParseLine(std::string_view(part));
        if (parsed && std::ranges::none_of(controllers, [&](const SavedController& known) {
                return known.number == parsed->number || known.address == parsed->address;
            }))
        {
            controllers.push_back(*parsed);
        }
    }
    return controllers;
}

std::string FormatSavedControllers(std::span<const SavedController> controllers)
{
    std::string text;
    for (const auto& [number, address] : controllers)
    {
        text += std::format("{} {}\n", number,
                            bluetooth::FormatAddress(address, bluetooth::AddressDisplay::Full));
    }
    return text;
}

std::expected<std::vector<SavedController>, std::string> LoadControllers()
{
    const auto path = FilePath();
    if (!path)
    {
        return std::unexpected(path.error());
    }
    std::error_code error;
    if (!std::filesystem::exists(*path, error) && !error)
    {
        return std::vector<SavedController>{};
    }
    std::ifstream file(*path, std::ios::binary);
    std::string text(kMaximumFileSize, '\0');
    file.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (!file.is_open() || file.bad())
    {
        return std::unexpected("could not read the saved controllers");
    }
    text.resize(static_cast<std::size_t>(file.gcount()));
    return ParseSavedControllers(text);
}

std::expected<void, std::string> SaveControllers(std::span<const SavedController> controllers)
{
    const auto path = FilePath();
    if (!path)
    {
        return std::unexpected(path.error());
    }
    const auto failure = std::unexpected(std::string("could not save the list of controllers"));
    std::error_code error;
    std::filesystem::create_directories(path->parent_path(), error);
    // Replaces the old file only once the new one is complete.
    auto unfinished = *path;
    unfinished += L".new";
    {
        std::ofstream file(unfinished, std::ios::binary | std::ios::trunc);
        file << FormatSavedControllers(controllers);
        file.close();
        if (!file)
        {
            return failure;
        }
    }
    std::filesystem::rename(unfinished, *path, error);
    if (error)
    {
        return failure;
    }
    return {};
}

} // namespace switch2::emulation
