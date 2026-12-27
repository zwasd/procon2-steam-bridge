#include "commands.h"
#include "find_controller.h"
#include "input_watch.h"
#include "options.h"
#include "sound_file.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/common/console.h"
#include "switch2/common/errors.h"
#include "switch2/common/fine_timer.h"
#include "switch2/protocol/headset_audio.h"
#include "switch2/protocol/input_report.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <expected>
#include <fstream>
#include <print>
#include <span>
#include <string_view>
#include <thread>
#include <vector>

namespace switch2::diagnostic
{
namespace
{

using namespace std::chrono_literals;
using bluetooth::ControllerConnection;
using common::Describe;
using common::StopRequested;

// Returns early if the link fails or a stop is requested.
Result Play(ControllerConnection& connection, std::span<const protocol::HeadsetPacket> packets)
{
    const common::FineTimer fineTimer;
    std::size_t mostWaiting = 0;
    std::size_t late = 0;
    std::size_t restarts = 0;
    Result result;
    auto next = std::chrono::steady_clock::now();
    const auto send = [&](const protocol::HeadsetWrite& half) {
        std::this_thread::sleep_until(next);
        late += std::chrono::steady_clock::now() - next > 5ms ? 1U : 0U;
        if (const auto sent = connection.SendSound(half); !sent)
        {
            result = std::unexpected(Describe(sent.error()));
        }
        mostWaiting = std::max(mostWaiting, connection.WaitingSounds().value_or(0));
        return result.has_value();
    };
    std::size_t sent = 0;
    for (const auto& packet : packets)
    {
        const auto [first, second] = protocol::SplitHeadsetPacket(packet);
        const auto start = next;
        if (StopRequested() || !send(first))
        {
            break;
        }
        next = start + 5ms;
        if (!send(second))
        {
            break;
        }
        next = start + 20ms;
        // After a long delay, carry on from now instead of sending a burst.
        if (const auto now = std::chrono::steady_clock::now(); now > next + 20ms)
        {
            next = now;
            ++restarts;
        }
        ++sent;
    }
    std::println("Sent {} of {} packets. At most {} half packets waited, {} were over 5 ms late, "
                 "{} restarts.",
                 sent, packets.size(), mostWaiting, late, restarts);
    return result;
}

void PrintSoundCommands()
{
    const auto print = [](std::string_view what, std::span<const std::byte> command) {
        std::println("  {:<22}{}", what, FormatBytes(command));
    };
    std::println("Commands, in this order:");
    print("headphone output on", protocol::MakeSetHeadsetOutput(true));
    print("stable mode", protocol::MakeSetStableHeadsetMode());
    print("48 kHz, 2, 240 bytes", protocol::MakeSetHeadsetFormat());
    std::println("  then the sound, in two parts of {} bytes every 20 ms",
                 protocol::kHeadsetWriteSize);
    print("headphone output off", protocol::MakeSetHeadsetOutput(false));
}

Result PlaySound(const Options& options, std::span<const protocol::HeadsetPacket> packets)
{
    auto connection = ConnectToController(options);
    if (!connection)
    {
        return std::unexpected(connection.error());
    }
    const auto watch = WatchInput(*connection);
    if (!watch)
    {
        return std::unexpected(watch.error());
    }
    PrintLinkParameters(*connection);
    std::println("Headphones reported: {}",
                 (*watch)->Latest().IsPressed(protocol::Button::Headset) ? "yes" : "no");
    if (const auto prepared = connection->PrepareSound(); !prepared)
    {
        return std::unexpected(Describe(prepared.error()));
    }
    if (const auto started = connection->Commands().StartSound(); !started)
    {
        return std::unexpected(Describe(started.error()));
    }
    std::println("Playing...");
    (*watch)->Restart();
    const auto played = Play(*connection, packets);
    (*watch)->Print("while playing");
    if (const auto stopped = connection->FinalCommands().StopSound(); !stopped)
    {
        std::println("Warning: could not turn the headphone output off ({}).",
                     Describe(stopped.error()));
    }
    std::println("Disconnected during the test: {}", connection->WasDisconnected());
    return played;
}

} // namespace

Result Sound(const Options& options)
{
    std::ifstream file(options.sound);
    const auto sound = ReadSoundFile(file);
    if (!sound)
    {
        return std::unexpected(sound.error());
    }
    PrintSoundCommands();
    // Published: the controller needs some silence first, and holds up to 155 ms of sound.
    constexpr std::size_t kSilentPackets = 8;
    constexpr std::size_t kLastPackets = 15;
    std::vector packets(kSilentPackets, protocol::MakeSilentHeadsetPacket());
    packets.insert(packets.end(), sound->begin(), sound->end());
    packets.insert(packets.end(), kLastPackets, protocol::MakeSilentHeadsetPacket());
    std::println("Sound: {} packets, {:.1f} s.", packets.size(),
                 static_cast<double>(packets.size()) * 0.02);
    if (!options.sendSound)
    {
        std::println("Nothing was sent. Add --send to connect and play it.");
        return {};
    }
    return PlaySound(options, packets);
}

} // namespace switch2::diagnostic
