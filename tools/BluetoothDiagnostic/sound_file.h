#pragma once

#include "switch2/protocol/headset_audio.h"

#include <cstddef>
#include <expected>
#include <istream>
#include <string>
#include <vector>

namespace switch2::diagnostic
{

inline constexpr std::size_t kMaximumSoundPackets = 3000; // One minute.

// Reads encoded sound: one packet per line, as 480 hexadecimal digits. The error is a message for
// the user. Packets that the controller is not known to play are refused.
[[nodiscard]] std::expected<std::vector<protocol::HeadsetPacket>, std::string> ReadSoundFile(
    std::istream& input);

} // namespace switch2::diagnostic
