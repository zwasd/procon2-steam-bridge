#include "switch2/audio/headset_encoder.h"
#include "switch2/audio/sound_buffer.h"
#include "switch2/audio/volume.h"

#include <opus.h>
#include <opus_defines.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <numbers>
#include <span>
#include <vector>

#include <gtest/gtest.h>

namespace switch2::audio
{
namespace
{

// A tone on the left and the same one upside down on the right, continuing from `position`.
std::vector<float> Tone(std::size_t frames, std::size_t& position)
{
    std::vector<float> samples;
    for (std::size_t i = 0; i < frames; ++i)
    {
        constexpr double kFrequency = 500.0;
        const auto value =
            static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * kFrequency *
                                              static_cast<double>(position++) / kSampleRate));
        samples.push_back(value);
        samples.push_back(-value);
    }
    return samples;
}

bool IsSilent(const PacketSamples& samples)
{
    return std::ranges::all_of(samples, [](float value) { return value == 0.0F; });
}

// A sudden jump would be heard as a click. This tone moves by at most 0.033 from frame to frame.
float LargestJump(const std::vector<float>& samples)
{
    float largest = 0.0F;
    for (std::size_t i = kChannels; i < samples.size(); ++i)
    {
        largest = std::max(largest, std::abs(samples[i] - samples[i - kChannels]));
    }
    return largest;
}
constexpr float kSmooth = 0.035F;

TEST(SoundBufferTest, WaitsForEnoughSoundThenPassesItOnUnchanged)
{
    SoundBuffer buffer;
    std::size_t position = 0;
    const auto tone = Tone(SoundBuffer::kTargetFrames, position);
    EXPECT_TRUE(IsSilent(buffer.Read()));
    buffer.Write(std::span(tone).first(tone.size() - 2));
    EXPECT_TRUE(IsSilent(buffer.Read()));
    buffer.Write(std::span(tone).last(2));
    EXPECT_TRUE(std::ranges::equal(buffer.Read(), std::span(tone).first(kPacketFrames * 2)));
}

TEST(SoundBufferTest, FadesOutWhenTheSoundEnds)
{
    SoundBuffer buffer;
    buffer.Write(std::vector<float>((SoundBuffer::kTargetFrames + 100) * kChannels, 0.5F));
    EXPECT_FALSE(IsSilent(buffer.Read()));
    EXPECT_FALSE(IsSilent(buffer.Read()));
    const auto last = buffer.Read();
    EXPECT_FLOAT_EQ(last.front(), 0.5F);
    EXPECT_LT(last[99 * kChannels], 0.02F);
    EXPECT_EQ(last.back(), 0.0F);
    EXPECT_TRUE(IsSilent(buffer.Read()));
}

TEST(SoundBufferTest, DropsOldSoundInsteadOfFallingBehind)
{
    SoundBuffer buffer;
    buffer.Write(std::vector<float>((SoundBuffer::kMaximumFrames + 1) * kChannels, 0.5F));
    int packets = 0;
    while (!IsSilent(buffer.Read()))
    {
        ASSERT_LT(++packets, 100);
    }
    EXPECT_LE(packets, 3);
}

// The two clocks are never exactly equal. Here the PC's is 0.1% off, far more than a real one.
TEST(SoundBufferTest, StaysSmoothWhenTheClocksDiffer)
{
    for (const std::size_t tenMilliseconds : {479U, 480U, 481U})
    {
        SoundBuffer buffer;
        std::size_t position = 0;
        std::vector<float> heard;
        for (int i = 0; i < 3; ++i)
        {
            buffer.Write(Tone(tenMilliseconds, position));
        }
        for (int i = 0; i < 3000; ++i) // One minute.
        {
            buffer.Write(Tone(tenMilliseconds, position));
            heard.append_range(buffer.Read());
            buffer.Write(Tone(tenMilliseconds, position));
        }
        EXPECT_LT(LargestJump(heard), kSmooth) << tenMilliseconds;
        const auto silent = std::ranges::count(heard, 0.0F);
        EXPECT_LT(silent, static_cast<std::ptrdiff_t>(heard.size() / 20)) << tenMilliseconds;
    }
}

TEST(VolumeTest, GoesFromSilentToUnchanged)
{
    EXPECT_EQ(VolumeToGain(0), 0.0F);
    EXPECT_FLOAT_EQ(VolumeToGain(kMaximumVolume), 1.0F);
    EXPECT_FLOAT_EQ(VolumeToGain(kMaximumVolume + 1), 1.0F);
    EXPECT_NEAR(VolumeToGain(5), 0.1F, 1e-6F);
    EXPECT_LT(VolumeToGain(kDefaultVolume), 0.07F);
}

TEST(VolumeTest, ChangesSmoothlyAndStaysInRange)
{
    PacketSamples samples{};
    samples.fill(1.0F);
    samples[4] = std::numeric_limits<float>::quiet_NaN();
    samples[6] = 1000.0F;
    ApplyGain(samples, 0.0F, 1.0F);
    EXPECT_LT(samples.front(), 0.01F);
    EXPECT_FLOAT_EQ(samples.back(), 1.0F);
    EXPECT_EQ(samples[4], 0.0F);
    EXPECT_EQ(samples[6], 1.0F);
}

struct DestroyDecoder
{
    void operator()(OpusDecoder* decoder) const
    {
        opus_decoder_destroy(decoder);
    }
};

TEST(HeadsetEncoderTest, MakesPacketsThatDecodeToTheSameSound)
{
    auto encoder = HeadsetEncoder::Create();
    ASSERT_TRUE(encoder.has_value());
    int error = OPUS_OK;
    const std::unique_ptr<OpusDecoder, DestroyDecoder> decoder(
        opus_decoder_create(kSampleRate, kChannels, &error));
    ASSERT_EQ(error, OPUS_OK);

    std::size_t position = 0;
    std::vector<float> heard;
    for (int i = 0; i < 20; ++i)
    {
        PacketSamples samples{};
        std::ranges::copy(Tone(kPacketFrames, position), samples.begin());
        const auto packet = encoder->Encode(samples); // Checks the form too.
        ASSERT_TRUE(packet.has_value());
        std::vector<unsigned char> bytes;
        for (const std::byte value : *packet)
        {
            bytes.push_back(std::to_integer<unsigned char>(value));
        }
        PacketSamples decoded{};
        ASSERT_EQ(opus_decode_float(decoder.get(), bytes.data(), static_cast<int>(bytes.size()),
                                    decoded.data(), kPacketFrames, 0),
                  static_cast<int>(kPacketFrames));
        if (i >= 2)
        {
            heard.append_range(decoded);
        }
    }
    EXPECT_NEAR(std::ranges::max(heard), 0.5F, 0.05F); // Compression is not exact.
    EXPECT_LT(LargestJump(heard), kSmooth);
    for (std::size_t i = 0; i < heard.size(); i += kChannels)
    {
        ASSERT_NEAR(heard[i], -heard[i + 1], 0.02F); // Left and right did not change places.
    }
}

TEST(HeadsetEncoderTest, EncodesSilenceInTheSameForm)
{
    auto encoder = HeadsetEncoder::Create();
    ASSERT_TRUE(encoder.has_value());
    for (int i = 0; i < 10; ++i)
    {
        EXPECT_TRUE(encoder->Encode({}).has_value());
    }
}

} // namespace
} // namespace switch2::audio
