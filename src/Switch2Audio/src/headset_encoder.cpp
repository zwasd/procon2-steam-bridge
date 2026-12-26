#include "switch2/audio/headset_encoder.h"

#include "switch2/audio/sound_buffer.h"
#include "switch2/protocol/headset_audio.h"

#include <opus.h>
#include <opus_defines.h>
#include <opus_types.h>

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>

namespace switch2::audio
{
namespace
{

constexpr opus_int32 kPacketsPerSecond = 50;
constexpr opus_int32 kBitRate = protocol::kHeadsetPacketSize * 8 * kPacketsPerSecond;

// The library's settings are macros around a function with variable arguments.
// NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
bool Configure(OpusEncoder* encoder)
{
    return opus_encoder_ctl(encoder, OPUS_SET_BITRATE(kBitRate)) == OPUS_OK &&
           opus_encoder_ctl(encoder, OPUS_SET_VBR(0)) == OPUS_OK &&
           opus_encoder_ctl(encoder, OPUS_SET_FORCE_CHANNELS(static_cast<int>(kChannels))) ==
               OPUS_OK &&
           opus_encoder_ctl(encoder, OPUS_SET_BANDWIDTH(OPUS_BANDWIDTH_FULLBAND)) == OPUS_OK;
}
// NOLINTEND(cppcoreguidelines-pro-type-vararg)

} // namespace

void HeadsetEncoder::Destroy::operator()(OpusEncoder* encoder) const
{
    opus_encoder_destroy(encoder);
}

HeadsetEncoder::HeadsetEncoder(Handle encoder) : encoder_(std::move(encoder)) {}

std::optional<HeadsetEncoder> HeadsetEncoder::Create()
{
    int error = OPUS_OK;
    // This mode uses only CELT, which is what the controller plays.
    Handle encoder(opus_encoder_create(static_cast<opus_int32>(kSampleRate),
                                       static_cast<int>(kChannels),
                                       OPUS_APPLICATION_RESTRICTED_LOWDELAY, &error));
    if (error != OPUS_OK || !encoder || !Configure(encoder.get()))
    {
        return std::nullopt;
    }
    return HeadsetEncoder(std::move(encoder));
}

std::optional<protocol::HeadsetPacket> HeadsetEncoder::Encode(const PacketSamples& samples)
{
    std::array<unsigned char, protocol::kHeadsetPacketSize> encoded{};
    const auto size =
        opus_encode_float(encoder_.get(), samples.data(), static_cast<int>(kPacketFrames),
                          encoded.data(), static_cast<opus_int32>(encoded.size()));
    if (std::cmp_not_equal(size, encoded.size()))
    {
        return std::nullopt;
    }
    protocol::HeadsetPacket packet{};
    for (std::size_t i = 0; i < packet.size(); ++i)
    {
        packet[i] = std::byte{encoded[i]};
    }
    return protocol::IsHeadsetPacket(packet) ? std::optional(packet) : std::nullopt;
}

} // namespace switch2::audio
