#include "saved_volume.h"

#include "saved_file.h"

#include <charconv>
#include <expected>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace switch2::emulation
{
namespace
{

constexpr std::wstring_view kFileName = L"volume.txt";

} // namespace

std::optional<unsigned> ParseVolume(std::string_view text, unsigned maximum)
{
    if (const auto end = text.find_last_not_of("\r\n"); end != std::string_view::npos)
    {
        text = text.substr(0, end + 1);
    }
    unsigned volume = 0;
    const char* const end = std::to_address(text.end());
    const auto [stopped, error] = std::from_chars(std::to_address(text.begin()), end, volume);
    if (error != std::errc{} || stopped != end || volume > maximum)
    {
        return std::nullopt;
    }
    return volume;
}

unsigned LoadVolume(unsigned maximum, unsigned otherwise)
{
    const auto text = ReadSavedFile(kFileName);
    if (!text || !*text)
    {
        return otherwise;
    }
    return ParseVolume(**text, maximum).value_or(otherwise);
}

std::expected<void, std::string> SaveVolume(unsigned volume)
{
    return WriteSavedFile(kFileName, std::format("{}\n", volume))
        .transform_error(
            [](const std::string& error) { return "The volume was not saved: " + error; });
}

} // namespace switch2::emulation
