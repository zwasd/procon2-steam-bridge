#include "sound_player.h"

#include "switch2/audio/headset_encoder.h"
#include "switch2/audio/loopback_capture.h"
#include "switch2/audio/sound_buffer.h"
#include "switch2/audio/volume.h"
#include "switch2/bluetooth/connection.h"
#include "switch2/common/console.h"
#include "switch2/common/fine_timer.h"
#include "switch2/protocol/headset_audio.h"
#include "switch2/sessions/controller_link.h"

#include <windows.h>

#include <winrt/base.h>

#include <chrono>
#include <cstddef>
#include <exception>
#include <expected>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>

namespace switch2::sessions
{
namespace
{

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
using Result = std::expected<void, std::string>;

constexpr auto kPacketTime = 20ms;
constexpr auto kSecondHalfDelay = 5ms;
// Published: the controller needs some silence first.
constexpr int kFirstPackets = 8;
// Published: it holds up to 155 ms of sound, which must end before its output is turned off.
constexpr int kLastPackets = 15;

// Sends packets at the right moments.
class PacketSender
{
  public:
    explicit PacketSender(bluetooth::ControllerConnection& connection) : connection_(&connection) {}

    void WaitForNext() const
    {
        std::this_thread::sleep_until(next_);
    }

    // Leaves a packet out if the link is busy, because late sound is worse than missing sound.
    [[nodiscard]] Result Send(const protocol::HeadsetPacket& packet)
    {
        constexpr std::size_t kMaximumWaiting = 8; // 80 ms.
        constexpr int kMaximumSkipped = 100;       // 2 s.
        const auto start = next_;
        next_ = start + kPacketTime;
        const auto waiting = connection_->WaitingSounds();
        if (!waiting)
        {
            return std::unexpected(common::Describe(waiting.error()));
        }
        if (*waiting > kMaximumWaiting)
        {
            return ++skipped_ < kMaximumSkipped ? Result()
                                                : std::unexpected("the Bluetooth link is too slow");
        }
        skipped_ = 0;
        const auto [first, second] = protocol::SplitHeadsetPacket(packet);
        if (const auto sent = connection_->SendSound(first); !sent)
        {
            return std::unexpected(common::Describe(sent.error()));
        }
        std::this_thread::sleep_until(start + kSecondHalfDelay);
        if (const auto sent = connection_->SendSound(second); !sent)
        {
            return std::unexpected(common::Describe(sent.error()));
        }
        // After a long delay, carry on from now instead of sending a burst.
        if (const auto now = Clock::now(); now > next_ + kPacketTime)
        {
            next_ = now;
        }
        return {};
    }

    [[nodiscard]] Result SendSilence(int packets)
    {
        for (int i = 0; i < packets; ++i)
        {
            WaitForNext();
            if (const auto sent = Send(protocol::MakeSilentHeadsetPacket()); !sent)
            {
                return sent;
            }
        }
        return {};
    }

  private:
    bluetooth::ControllerConnection* connection_;
    Clock::time_point next_{Clock::now()};
    int skipped_{};
};

Result SendPcSound(const std::stop_token& stopToken, bluetooth::ControllerConnection& connection,
                   audio::SoundBuffer& buffer, const ControllerLink& link)
{
    auto encoder = audio::HeadsetEncoder::Create();
    if (!encoder)
    {
        return std::unexpected("the encoder could not start");
    }
    PacketSender sender(connection);
    if (const auto sent = sender.SendSilence(kFirstPackets); !sent)
    {
        return sent;
    }
    float gain = 0.0F;
    bool stopping = false;
    while (!stopping)
    {
        sender.WaitForNext();
        stopping = stopToken.stop_requested(); // Then this packet fades out.
        const float target = stopping ? 0.0F : audio::VolumeToGain(link.volume);
        auto samples = buffer.Read();
        audio::ApplyGain(samples, std::exchange(gain, target), target);
        const auto packet = encoder->Encode(samples);
        if (!packet)
        {
            return std::unexpected("the encoder failed");
        }
        if (const auto sent = sender.Send(*packet); !sent)
        {
            return sent;
        }
    }
    return sender.SendSilence(kLastPackets);
}

} // namespace

SoundPlayer::SoundPlayer(bluetooth::ControllerConnection& connection,
                         std::shared_ptr<ControllerLink> link)
    : connection_(&connection), link_(std::move(link)),
      capture_([this](const std::stop_token& stopToken) { Capture(stopToken); }),
      sender_([this](const std::stop_token& stopToken) { Send(stopToken); })
{
}

bool SoundPlayer::HasFailed() const
{
    return failed_;
}

// An exception must not leave either thread, because that would end the program.
void SoundPlayer::Capture(const std::stop_token& stopToken)
{
    try
    {
        audio::CapturePcSound(stopToken, buffer_,
                              [this](const std::string& problem) { link_->status.Warn(problem); });
    }
    catch (const winrt::hresult_error& error)
    {
        link_->status.Warn("the PC's sound is unavailable: " + winrt::to_string(error.message()));
        failed_ = true;
    }
    catch (const std::exception& error)
    {
        link_->status.Warn(std::string("the PC's sound is unavailable: ") + error.what());
        failed_ = true;
    }
}

void SoundPlayer::Send(const std::stop_token& stopToken)
{
    const common::FineTimer fineTimer;
    // A late packet can be heard. If this fails, the sound only stutters more easily.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    Result result;
    try
    {
        winrt::init_apartment();
        result = SendPcSound(stopToken, *connection_, buffer_, *link_);
    }
    catch (const winrt::hresult_error& error)
    {
        result = std::unexpected(winrt::to_string(error.message()));
    }
    catch (const std::exception& error)
    {
        result = std::unexpected(std::string(error.what()));
    }
    if (!result && !connection_->WasDisconnected())
    {
        link_->status.Warn("headphone sound stopped: " + result.error());
        failed_ = true;
    }
}

} // namespace switch2::sessions
