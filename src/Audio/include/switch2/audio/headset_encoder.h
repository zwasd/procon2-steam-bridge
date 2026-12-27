#pragma once

#include "switch2/audio/sound_buffer.h"
#include "switch2/protocol/headset_audio.h"

#include <memory>
#include <optional>

struct OpusEncoder;

namespace switch2::audio
{

// Encodes sound in the one form that the controller is known to play.
class HeadsetEncoder
{
  public:
    // Nothing if the encoder could not be set up.
    [[nodiscard]] static std::optional<HeadsetEncoder> Create();

    // Nothing if the result is not of that form, so do not send it.
    [[nodiscard]] std::optional<protocol::HeadsetPacket> Encode(const PacketSamples& samples);

  private:
    struct Destroy
    {
        void operator()(OpusEncoder* encoder) const;
    };
    using Handle = std::unique_ptr<OpusEncoder, Destroy>;
    explicit HeadsetEncoder(Handle encoder);

    Handle encoder_;
};

} // namespace switch2::audio
