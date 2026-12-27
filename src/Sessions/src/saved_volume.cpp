#include "switch2/sessions/saved_volume.h"

#include "saved_file.h"

#include <charconv>
#include <memory>
#include <optional>
#include <string_view>
#include <system_error>

namespace switch2::sessions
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

} // namespace switch2::sessions
