#include "sound_file.h"

#include "switch2/protocol/headset_audio.h"

#include <cstddef>
#include <expected>
#include <format>
#include <istream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace switch2::diagnostic
{
namespace
{

std::optional<unsigned> HexValue(char digit)
{
    if (digit >= '0' && digit <= '9')
    {
        return digit - '0';
    }
    if (digit >= 'a' && digit <= 'f')
    {
        return digit - 'a' + 10;
    }
    if (digit >= 'A' && digit <= 'F')
    {
        return digit - 'A' + 10;
    }
    return std::nullopt;
}

std::optional<protocol::HeadsetPacket> ParsePacket(std::string_view line)
{
    protocol::HeadsetPacket packet{};
    if (line.size() != packet.size() * 2)
    {
        return std::nullopt;
    }
    for (std::byte& value : packet)
    {
        const auto high = HexValue(line[0]);
        const auto low = HexValue(line[1]);
        if (!high || !low)
        {
            return std::nullopt;
        }
        value = static_cast<std::byte>((*high << 4U) | *low);
        line.remove_prefix(2);
    }
    return protocol::IsHeadsetPacket(packet) ? std::optional(packet) : std::nullopt;
}

} // namespace

std::expected<std::vector<protocol::HeadsetPacket>, std::string> ReadSoundFile(std::istream& input)
{
    std::vector<protocol::HeadsetPacket> packets;
    for (std::string line; std::getline(input, line);)
    {
        if (line.ends_with('\r'))
        {
            line.pop_back();
        }
        const auto packet = ParsePacket(line);
        if (!packet || packets.size() == kMaximumSoundPackets)
        {
            return std::unexpected(
                std::format("line {} of the sound file is not usable", packets.size() + 1));
        }
        packets.push_back(*packet);
    }
    if (packets.empty())
    {
        return std::unexpected("the sound file is empty or cannot be read");
    }
    return packets;
}

} // namespace switch2::diagnostic
