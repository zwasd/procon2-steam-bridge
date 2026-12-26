#include "saved_controllers.h"

#include "saved_file.h"
#include "saved_volume.h"
#include "selection.h"

#include "switch2/bluetooth/types.h"

#include <algorithm>
#include <expected>
#include <format>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace switch2::emulation
{
namespace
{

constexpr std::wstring_view kFileName = L"controllers.txt";
constexpr std::string_view kSoundSuffix = " sound";
constexpr std::string_view kVolumeWord = " volume ";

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
    const bool sound = line.ends_with(kSoundSuffix);
    if (sound)
    {
        line.remove_suffix(kSoundSuffix.size());
    }
    std::optional<unsigned> volume;
    if (const auto start = line.find(kVolumeWord); start != std::string_view::npos)
    {
        volume = ParseVolume(line.substr(start + kVolumeWord.size()), kMaximumSavedVolume);
        if (!volume)
        {
            return std::nullopt;
        }
        line = line.substr(0, start);
    }
    if (line.size() < 3)
    {
        return std::nullopt; // Nothing but the suffix followed the number.
    }
    const auto device = tools::ParseDeviceSelector(line.substr(2));
    if (!device || device->lastByteOnly || device->address == 0)
    {
        return std::nullopt;
    }
    return SavedController{.number = static_cast<unsigned>(line[0] - '0'),
                           .address = device->address,
                           .sound = sound,
                           .volume = volume};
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
    for (const auto& [number, address, sound, volume] : controllers)
    {
        text += std::format("{} {}{}{}\n", number,
                            bluetooth::FormatAddress(address, bluetooth::AddressDisplay::Full),
                            volume ? std::format("{}{}", kVolumeWord, *volume) : "",
                            sound ? kSoundSuffix : "");
    }
    return text;
}

std::expected<std::vector<SavedController>, std::string> LoadControllers()
{
    return ReadSavedFile(kFileName)
        .transform([](const auto& text) { return ParseSavedControllers(text.value_or("")); })
        .transform_error([](const std::string& error) {
            return "The saved controllers are unavailable: " + error;
        });
}

std::expected<void, std::string> SaveControllers(std::span<const SavedController> controllers)
{
    return WriteSavedFile(kFileName, FormatSavedControllers(controllers))
        .transform_error([](const std::string& error) {
            return "The list of controllers was not saved: " + error;
        });
}

} // namespace switch2::emulation
