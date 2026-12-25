#include "controller_input.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/bluetooth/scanner.h"
#include "switch2/core/motion_tracker.h"
#include "switch2/emulation/stick_scaling.h"

#include <windows.h>

#include <winrt/base.h>

#include <chrono>
#include <exception>
#include <expected>
#include <format>
#include <numbers>
#include <print>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace switch2::emulation
{
namespace
{

using namespace std::chrono_literals;
using bluetooth::BluetoothError;
using bluetooth::ControllerConnection;

constexpr auto kScanDuration = 30s;
constexpr auto kRetryDelay = 2s;
constexpr auto kRumbleInterval = 15ms; // About one per Bluetooth connection interval.

std::string Describe(const BluetoothError& error)
{
    return std::string(bluetooth::ToString(error.code)) + ": " + error.detail;
}

void Wait(const std::stop_token& stopToken, std::chrono::milliseconds duration)
{
    const auto end = std::chrono::steady_clock::now() + duration;
    while (!stopToken.stop_requested() && std::chrono::steady_clock::now() < end)
    {
        std::this_thread::sleep_for(50ms);
    }
}

// Empty if no controller was in pairing mode during this scan.
std::expected<std::optional<bluetooth::DiscoveredController>, std::string> FindController(
    const std::stop_token& stopToken, const std::optional<diagnostic::DeviceSelector>& device)
{
    const auto found = bluetooth::ScanForControllers(
        {.duration = kScanDuration,
         .onAdvertisement =
             [device](const auto& candidate) {
                 return diagnostic::IsProControllerReady(candidate, device);
             },
         // With no device named, check that there is only one to choose from.
         .settleTime = device ? 0ms : 1000ms},
        stopToken);
    if (!found)
    {
        return std::unexpected(Describe(found.error()));
    }
    std::vector<bluetooth::DiscoveredController> ready;
    for (const auto& controller : found->controllers)
    {
        if (diagnostic::IsProControllerReady(controller, device))
        {
            ready.push_back(controller);
        }
    }
    if (ready.empty())
    {
        return std::nullopt;
    }
    return diagnostic::ChooseController(ready, device).transform([](const auto& chosen) {
        return std::optional(chosen);
    });
}

std::string Describe(const protocol::StickCalibration& calibration)
{
    const auto axis = [](const protocol::AxisCalibration& values) {
        return std::format("{} (-{}, +{})", values.centre, values.rangeBelow, values.rangeAbove);
    };
    return std::format("X {}, Y {}", axis(calibration.x), axis(calibration.y));
}

// Nothing if it could not be read. The sticks still work then, but may rest slightly off centre.
std::optional<bluetooth::StickCalibrations> ReadCalibration(ControllerConnection& connection)
{
    const auto calibration = connection.ReadStickCalibration();
    if (!calibration)
    {
        std::println("Warning: using approximate stick calibration ({}).",
                     Describe(calibration.error()));
        return std::nullopt;
    }
    std::println("Stick calibration: left {}; right {}", Describe(calibration->left),
                 Describe(calibration->right));
    return *calibration;
}

// Buttons and sticks still work if this fails.
void StartMotion(ControllerConnection& connection, core::MotionTracker& tracker)
{
    tracker.Restart();
    tracker.SetRotationOffset({});
    if (const auto motion = connection.EnableMotion(); !motion)
    {
        std::println("Warning: motion is unavailable ({}).", Describe(motion.error()));
        return;
    }
    const auto offset = connection.ReadRotationOffset();
    if (!offset)
    {
        std::println("Warning: motion may drift ({}).", Describe(offset.error()));
        return;
    }
    constexpr double kDegrees = 180.0 / std::numbers::pi;
    std::println("Motion offset: X {:.2f}, Y {:.2f}, Z {:.2f} degrees per second",
                 offset->at(0) * kDegrees, offset->at(1) * kDegrees, offset->at(2) * kDegrees);
    tracker.SetRotationOffset(*offset);
}

// Plays rumble until a stop is requested or the connection is lost, and then ends it.
void PlayRumble(const std::stop_token& stopToken, ControllerConnection& connection,
                const core::LatestRumble& rumble)
{
    core::RumbleSequence sequence;
    bool warned = false;
    // Each stop is sent several times, so carry on until there is nothing left to send.
    for (bool finished = false; !finished && !connection.WasDisconnected();)
    {
        const auto now = std::chrono::steady_clock::now();
        const bool stopping = stopToken.stop_requested();
        const auto report = sequence.Next(stopping ? protocol::MakeRumble(0) : rumble.Get(now));
        finished = stopping && !report;
        if (report)
        {
            const auto sent = connection.SendRumble(*report);
            if (!sent && !std::exchange(warned, true) && !connection.WasDisconnected())
            {
                std::println("Warning: rumble failed ({}).", Describe(sent.error()));
            }
        }
        std::this_thread::sleep_until(now + kRumbleInterval);
    }
}

std::expected<void, std::string> CopyInput(const std::stop_token& stopToken,
                                           const bluetooth::DiscoveredController& controller,
                                           std::optional<diagnostic::DeviceSelector>& device,
                                           const std::shared_ptr<core::LatestInput>& input,
                                           const std::shared_ptr<core::MotionTracker>& tracker,
                                           const core::LatestRumble& rumble)
{
    auto connection = ControllerConnection::Open(controller, stopToken);
    if (!connection)
    {
        return std::unexpected(Describe(connection.error()));
    }
    const auto calibration = ReadCalibration(*connection);
    StartMotion(*connection, *tracker);
    // Shared, because the callback may outlive this function by a moment.
    const auto started = connection->StartInput(
        bluetooth::InputReportKind::Common,
        [input, tracker, calibration](const bluetooth::InputReport& report) {
            if (auto state = protocol::ParseCommonInputReport(report.data); state)
            {
                if (calibration)
                {
                    state->leftStick = ScaleStick(state->leftStick, calibration->left);
                    state->rightStick = ScaleStick(state->rightStick, calibration->right);
                }
                tracker->Add(state->motion);
                state->motion.rotation = tracker->State().rotation;
                input->Update({.input = *state, .motion = tracker->State()}, report.receivedAt);
            }
        });
    if (!started)
    {
        return std::unexpected(Describe(started.error()));
    }
    std::println("Controller connected.");
    // From now on accept only this one. Another nearby must not take over if the link is lost.
    device = diagnostic::DeviceSelector{.address = controller.address, .lastByteOnly = false};
    PlayRumble(stopToken, *connection, rumble);
    const bool lost = connection->WasDisconnected();
    connection->StopInput();
    input->Clear();
    if (lost)
    {
        return std::unexpected("the controller disconnected");
    }
    return {};
}

void ConnectRepeatedly(const std::stop_token& stopToken,
                       std::optional<diagnostic::DeviceSelector> device,
                       const std::shared_ptr<core::LatestInput>& input,
                       const core::LatestRumble& rumble)
{
    // Kept between connections, so that the orientation does not jump.
    const auto tracker = std::make_shared<core::MotionTracker>();
    bool prompt = true;
    while (!stopToken.stop_requested())
    {
        if (prompt)
        {
            std::println("Hold the controller's sync button until the lights sweep.");
            prompt = false;
        }
        const auto found = FindController(stopToken, device);
        if (found && !*found)
        {
            continue; // Keep waiting quietly.
        }
        const auto result = found
                                ? CopyInput(stopToken, **found, device, input, tracker, rumble)
                                : std::expected<void, std::string>(std::unexpected(found.error()));
        if (!result && !stopToken.stop_requested())
        {
            std::println("Controller: {}.", result.error());
            prompt = true;
            Wait(stopToken, kRetryDelay);
        }
    }
}

} // namespace

void RunControllerInput(const std::stop_token& stopToken,
                        const std::optional<diagnostic::DeviceSelector>& device,
                        const std::shared_ptr<core::LatestInput>& input,
                        const core::LatestRumble& rumble)
{
    // An exception must not leave this thread, because that would end the program.
    try
    {
        winrt::init_apartment();
        ConnectRepeatedly(stopToken, device, input, rumble);
    }
    catch (const winrt::hresult_error& error)
    {
        std::println(stderr, "Bluetooth stopped: {}", winrt::to_string(error.message()));
    }
    catch (const std::exception& error)
    {
        std::println(stderr, "Bluetooth stopped: {}", error.what());
    }
    input->Clear();
}

} // namespace switch2::emulation
