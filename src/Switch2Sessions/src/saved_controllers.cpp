#include "switch2/sessions/saved_controllers.h"

#include "saved_file.h"

#include "switch2/bluetooth/types.h"
#include "switch2/common/selection.h"
#include "switch2/sessions/saved_volume.h"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <format>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace switch2::sessions
{
namespace
{

constexpr std::wstring_view kFileName = L"controllers.txt";
constexpr std::string_view kSoundSuffix = " sound";
constexpr std::string_view kVolumeWord = " volume ";
constexpr std::string_view kNameWord = " name ";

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
    std::string name;
    if (const auto start = line.find(kNameWord); start != std::string_view::npos)
    {
        name = CleanName(line.substr(start + kNameWord.size()));
        line = line.substr(0, start);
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
    const auto device = common::ParseDeviceSelector(line.substr(2));
    if (!device || device->lastByteOnly || device->address == 0)
    {
        return std::nullopt;
    }
    return SavedController{.number = static_cast<unsigned>(line[0] - '0'),
                           .address = device->address,
                           .sound = sound,
                           .volume = volume,
                           .name = std::move(name)};
}

} // namespace

std::string CleanName(std::string_view name)
{
    std::string clean;
    for (const char character : name)
    {
        const auto byte = static_cast<unsigned char>(character);
        // In UTF-8 the control characters from 0x80 to 0x9F are 0xC2 and then that byte.
        if (byte >= 0x80 && byte < 0xA0 && clean.ends_with('\xC2'))
        {
            clean.pop_back();
        }
        else if (byte >= 0x20 && byte != 0x7F && (byte != ' ' || !clean.empty()))
        {
            clean += character;
        }
    }
    if (clean.size() > kMaximumNameLength)
    {
        std::size_t end = kMaximumNameLength;
        while (end > 0 && (static_cast<unsigned char>(clean.at(end)) & 0xC0U) == 0x80U)
        {
            --end; // Not in the middle of a character.
        }
        clean.resize(end);
    }
    clean.erase(clean.find_last_not_of(' ') + 1);
    return clean;
}

std::string DefaultName(unsigned number)
{
    return std::format("Controller {}", number);
}

bool IsSameName(std::string_view one, std::string_view other)
{
    const auto lower = [](char character) {
        return character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a')
                                                    : character;
    };
    return std::ranges::equal(one, other, {}, lower, lower);
}

bool IsDefaultNameOfAnother(std::string_view name, unsigned number)
{
    return std::ranges::any_of(std::views::iota(1U, kMaximumControllers + 1), [&](unsigned other) {
        return other != number && IsSameName(name, DefaultName(other));
    });
}

std::vector<SavedController> ParseSavedControllers(std::string_view text)
{
    std::vector<SavedController> controllers;
    for (const auto part : std::views::split(text, '\n'))
    {
        auto parsed = ParseLine(std::string_view(part));
        if (parsed && std::ranges::none_of(controllers, [&](const SavedController& known) {
                return known.number == parsed->number || known.address == parsed->address;
            }))
        {
            const bool isTaken =
                IsDefaultNameOfAnother(parsed->name, parsed->number) ||
                std::ranges::any_of(controllers, [&](const SavedController& known) {
                    return IsSameName(known.name, parsed->name);
                });
            if (isTaken)
            {
                parsed->name.clear();
            }
            controllers.push_back(std::move(*parsed));
        }
    }
    return controllers;
}

std::string FormatSavedControllers(std::span<const SavedController> controllers)
{
    std::string text;
    for (const auto& [number, address, sound, volume, name] : controllers)
    {
        text += std::format("{} {}{}{}{}{}\n", number,
                            bluetooth::FormatAddress(address, bluetooth::AddressDisplay::Full),
                            volume ? std::format("{}{}", kVolumeWord, *volume) : "",
                            sound ? kSoundSuffix : "", name.empty() ? "" : kNameWord, name);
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

} // namespace switch2::sessions
