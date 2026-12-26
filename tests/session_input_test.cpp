#include "switch2/core/controller_state.h"
#include "switch2/core/latest_rumble.h"
#include "switch2/emulation/descriptors.h"
#include "switch2/protocol/controller_data.h"
#include "switch2/protocol/input_report.h"
#include "switch2/protocol/rumble.h"
#include "switch2/sessions/controller_link.h"
#include "switch2/sessions/host_requests.h"
#include "switch2/sessions/session_input.h"
#include "switch2/sessions/session_settings.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <variant>
#include <vector>

#include <gtest/gtest.h>

namespace switch2::sessions
{
namespace
{

using namespace std::chrono_literals;
using protocol::InputReportKind;

constexpr std::chrono::steady_clock::time_point kStart{10s};
constexpr std::size_t kFirstButtons = 3; // In report 0x09, after the ID, counter and power.

struct Session
{
    Session()
    {
        // The host starts input, so that reports are produced.
        std::vector<std::byte> command(16);
        command[0] = std::byte{0x03};
        command[1] = std::byte{0x91};
        command[3] = std::byte{0x0D};
        command[5] = std::byte{8};
        started = controller.HandleOut(emulation::kCommandEndpoint, command);
    }

    // The next report, or an empty one if the host should wait.
    std::vector<std::byte> Report(const SessionSettings& settings,
                                  std::chrono::steady_clock::time_point now = kStart)
    {
        EXPECT_TRUE(started);
        return PrepareReport(controller, settings, link, kStart, now)
                   ? controller.NextInputReport().value_or(std::vector<std::byte>{})
                   : std::vector<std::byte>{};
    }

    emulation::VirtualController controller;
    ControllerLink link;
    bool started{};
};

TEST(SessionInputTest, DemoGetsTheTimeSinceTheHostConnected)
{
    Session session;
    const SessionSettings demo{.demo = [](std::chrono::steady_clock::duration elapsed) {
        core::ControllerState state;
        state.input.buttons =
            elapsed == 300ms ? static_cast<std::uint32_t>(protocol::Button::B) : 0U;
        return state;
    }};
    EXPECT_EQ(session.Report(demo, kStart).at(kFirstButtons), std::byte{});
    EXPECT_EQ(session.Report(demo, kStart + 300ms).at(kFirstButtons), std::byte{0x01});
}

TEST(SessionInputTest, RebuiltInputReleasesButtonsWhenTheControllerGoesQuiet)
{
    Session session;
    const SessionSettings settings{.bluetooth = true};
    core::ControllerState state;
    state.input.buttons = static_cast<std::uint32_t>(protocol::Button::B);
    session.link.input.Update(state, kStart);

    EXPECT_EQ(session.Report(settings).at(kFirstButtons), std::byte{0x01});
    EXPECT_EQ(session.Report(settings, kStart + 1s).at(kFirstButtons), std::byte{});
}

TEST(SessionInputTest, NativeInputWaitsBetweenReportsAndRestsAfterSilence)
{
    Session session;
    const SessionSettings settings{.bluetooth = true, .mode = InputMode::Native};
    session.link.reports.Push(
        {.kind = InputReportKind::ProController, .body = std::vector(63, std::byte{0x5A})}, kStart);

    EXPECT_EQ(session.Report(settings).at(kFirstButtons), std::byte{0x5A});
    EXPECT_TRUE(session.Report(settings, kStart + 10ms).empty());
    EXPECT_EQ(session.Report(settings, kStart + 1s).at(kFirstButtons), std::byte{});
}

TEST(SessionInputTest, ControllerIsConnectedOnlyWhileItSendsInput)
{
    ControllerLink link;
    const SessionSettings rebuilt{.bluetooth = true};
    EXPECT_FALSE(IsControllerConnected(rebuilt, link, kStart));
    link.input.Update({}, kStart);
    EXPECT_TRUE(IsControllerConnected(rebuilt, link, kStart));
    EXPECT_FALSE(IsControllerConnected(rebuilt, link, kStart + 1s));

    EXPECT_TRUE(IsControllerConnected(SessionSettings{}, link, kStart + 1s));
}

TEST(SessionInputTest, NativeControllerIsConnectedOnlyOnceItsDataIsRead)
{
    ControllerLink link;
    const SessionSettings native{.bluetooth = true, .mode = InputMode::Native};
    link.reports.Push({.kind = InputReportKind::ProController, .body = {}}, kStart);
    EXPECT_FALSE(IsControllerConnected(native, link, kStart));
    link.data = std::make_shared<const protocol::ControllerData>();
    EXPECT_TRUE(IsControllerConnected(native, link, kStart));
    EXPECT_FALSE(IsControllerConnected(native, link, kStart + 1s));
}

TEST(HostRequestsTest, SendsStopsThenLightsThenNothing)
{
    const ControllerLink link;
    HostRequests requests(InputMode::Rebuilt, InputReportKind::Common);
    for (int i = 0; i < core::RumbleSequence::kStopReports; ++i)
    {
        EXPECT_TRUE(
            std::holds_alternative<protocol::RumbleReport>(requests.Next(link, kStart, false)));
    }
    EXPECT_TRUE(std::holds_alternative<SetLights>(requests.Next(link, kStart, false)));
    // Rebuilt input always uses the common report, whatever the host selects.
    EXPECT_TRUE(std::holds_alternative<NothingToSend>(requests.Next(link, kStart, false)));
}

TEST(HostRequestsTest, EndsVibrationBeforeFinishing)
{
    ControllerLink link;
    link.rumble.Set(protocol::MakeRumble(1000), kStart);
    HostRequests requests(InputMode::Rebuilt, InputReportKind::Common);
    EXPECT_TRUE(std::holds_alternative<protocol::RumbleReport>(requests.Next(link, kStart, false)));

    int stops = 0;
    while (std::holds_alternative<protocol::RumbleReport>(requests.Next(link, kStart, true)))
    {
        ASSERT_LT(++stops, 100);
    }
    EXPECT_EQ(stops, core::RumbleSequence::kStopReports);
    EXPECT_TRUE(std::holds_alternative<Finished>(requests.Next(link, kStart, true)));
}

// Skips what every connection starts with.
HostRequest NextOther(HostRequests& requests, const ControllerLink& link,
                      std::chrono::steady_clock::time_point now, bool stopping = false)
{
    for (int i = 0; i < 100; ++i)
    {
        auto request = requests.Next(link, now, stopping);
        if (!std::holds_alternative<protocol::RumbleReport>(request) &&
            !std::holds_alternative<SetLights>(request))
        {
            return request;
        }
    }
    return NothingToSend{};
}

TEST(HostRequestsTest, PlaysSoundOnlyWhenWantedAndWithHeadphones)
{
    constexpr auto kDelay = HostRequests::kHeadphonesDelay;
    ControllerLink link;
    HostRequests requests(InputMode::Rebuilt, InputReportKind::Common);
    link.wantsSound = true;
    EXPECT_TRUE(std::holds_alternative<NothingToSend>(NextOther(requests, link, kStart)));

    link.hasHeadphones = true;
    EXPECT_TRUE(std::holds_alternative<NothingToSend>(NextOther(requests, link, kStart)));
    EXPECT_TRUE(std::holds_alternative<StartSound>(NextOther(requests, link, kStart + kDelay)));
    EXPECT_TRUE(std::holds_alternative<NothingToSend>(NextOther(requests, link, kStart + kDelay)));

    link.hasHeadphones = false;
    EXPECT_TRUE(std::holds_alternative<StopSound>(NextOther(requests, link, kStart + kDelay)));
    EXPECT_TRUE(std::holds_alternative<NothingToSend>(NextOther(requests, link, kStart + kDelay)));

    // Plugged in again, so the delay starts again.
    link.hasHeadphones = true;
    const auto again = kStart + (2 * kDelay);
    EXPECT_TRUE(std::holds_alternative<NothingToSend>(NextOther(requests, link, again)));
    EXPECT_TRUE(std::holds_alternative<StartSound>(NextOther(requests, link, again + kDelay)));
    link.wantsSound = false;
    EXPECT_TRUE(std::holds_alternative<StopSound>(NextOther(requests, link, again + kDelay)));
}

TEST(HostRequestsTest, EndsSoundBeforeFinishing)
{
    constexpr auto kLater = kStart + HostRequests::kHeadphonesDelay;
    ControllerLink link;
    link.wantsSound = true;
    link.hasHeadphones = true;
    HostRequests requests(InputMode::Rebuilt, InputReportKind::Common);
    EXPECT_TRUE(std::holds_alternative<NothingToSend>(NextOther(requests, link, kStart)));
    EXPECT_TRUE(std::holds_alternative<StartSound>(NextOther(requests, link, kLater)));
    EXPECT_TRUE(std::holds_alternative<StopSound>(NextOther(requests, link, kLater, true)));
    EXPECT_TRUE(std::holds_alternative<Finished>(NextOther(requests, link, kLater, true)));
}

TEST(HostRequestsTest, SwitchesReportOnceInNativeMode)
{
    ControllerLink link;
    link.selectedReport = InputReportKind::Common;
    HostRequests requests(InputMode::Native, InputReportKind::ProController);
    int switches = 0;
    for (int i = 0; i < 20; ++i)
    {
        const auto request = requests.Next(link, kStart, false);
        if (const auto* const selected = std::get_if<SelectReport>(&request))
        {
            EXPECT_EQ(selected->kind, InputReportKind::Common);
            ++switches;
        }
    }
    EXPECT_EQ(switches, 1);
}

} // namespace
} // namespace switch2::sessions
