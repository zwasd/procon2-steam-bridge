#include "controller_input.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/bluetooth/scanner.h"
#include "switch2/core/motion_tracker.h"
#include "switch2/emulation/stick_scaling.h"

#include <windows.h>

#include <winrt/base.h>

#include <algorithm>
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

// Empty if no controller was ready during this scan.
std::expected<std::optional<bluetooth::DiscoveredController>, std::string> FindController(
    const std::stop_token& stopToken, const std::optional<diagnostic::DeviceSelector>& device,
    std::uint64_t ownAddress)
{
    const auto found = bluetooth::ScanForControllers(
        {.duration = kScanDuration,
         .onAdvertisement =
             [device, ownAddress](const auto& candidate) {
                 return diagnostic::IsProControllerReady(candidate, device, ownAddress);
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
        if (diagnostic::IsProControllerReady(controller, device, ownAddress))
        {
            ready.push_back(controller);
        }
    }
    if (ready.empty())
    {
        return std::nullopt;
    }
    return diagnostic::ChooseController(ready, device, ownAddress)
        .transform([](const auto& chosen) { return std::optional(chosen); });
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

bluetooth::InputReportKind SelectedKind(const ControllerLink& link)
{
    return link.selectedReport == 0x05 ? bluetooth::InputReportKind::Common
                                       : bluetooth::InputReportKind::ProController;
}

std::expected<void, BluetoothError> StartNativeInput(ControllerConnection& connection,
                                                     bluetooth::InputReportKind kind,
                                                     const std::shared_ptr<ControllerLink>& link)
{
    // Shared, because the callback may outlive this function by a moment.
    const auto started = connection.StartInput(
        kind, [link, id = std::to_underlying(kind)](bluetooth::InputReport report) {
            link->reports.Push({.reportId = id, .body = std::move(report.data)}, report.receivedAt);
        });
    if (started && !connection.ReportRateAccepted())
    {
        std::println("Warning: the controller refused the full report rate.");
    }
    return started;
}

std::expected<void, BluetoothError> StartRebuiltInput(
    ControllerConnection& connection, const std::shared_ptr<ControllerLink>& link,
    const std::shared_ptr<core::MotionTracker>& tracker)
{
    const auto calibration = ReadCalibration(connection);
    StartMotion(connection, *tracker);
    return connection.StartInput(
        bluetooth::InputReportKind::Common,
        [link, tracker, calibration](const bluetooth::InputReport& report) {
            if (auto state = protocol::ParseCommonInputReport(report.data); state)
            {
                if (calibration)
                {
                    state->leftStick = ScaleStick(state->leftStick, calibration->left);
                    state->rightStick = ScaleStick(state->rightStick, calibration->right);
                }
                tracker->Add(state->motion);
                state->motion.rotation = tracker->State().rotation;
                link->input.Update({.input = *state, .motion = tracker->State()},
                                   report.receivedAt);
            }
        });
}

// Passes on what the host asks for, until a stop is requested or the connection is lost, and then
// ends any vibration.
std::expected<void, BluetoothError> FollowHost(const std::stop_token& stopToken,
                                               ControllerConnection& connection, InputMode mode,
                                               bluetooth::InputReportKind kind,
                                               const std::shared_ptr<ControllerLink>& link)
{
    core::RumbleSequence sequence;
    bool warned = false;
    std::optional<std::uint8_t> shownLights;
    // Each stop is sent several times, so carry on until there is nothing left to send.
    for (bool finished = false; !finished && !connection.WasDisconnected();)
    {
        const auto now = std::chrono::steady_clock::now();
        const bool stopping = stopToken.stop_requested();
        const auto report =
            sequence.Next(stopping ? protocol::MakeRumble(0) : link->rumble.Get(now));
        finished = stopping && !report;
        if (report)
        {
            const auto sent = connection.SendRumble(*report);
            if (!sent && !std::exchange(warned, true) && !connection.WasDisconnected())
            {
                std::println("Warning: rumble failed ({}).", Describe(sent.error()));
            }
        }
        else if (stopping)
        {
            // Nothing more to do.
        }
        // These two wait for the controller, so do them only while it is not vibrating.
        else if (const std::uint8_t lights = link->playerLights; shownLights != lights)
        {
            shownLights = lights; // Not tried again if it fails, because it is not important.
            if (const auto set = connection.SetPlayerLights(lights); !set)
            {
                std::println("Warning: player lights failed ({}).", Describe(set.error()));
            }
        }
        else if (mode == InputMode::Native && SelectedKind(*link) != kind)
        {
            kind = SelectedKind(*link);
            if (const auto started = StartNativeInput(connection, kind, link); !started)
            {
                return started;
            }
        }
        std::this_thread::sleep_until(now + kRumbleInterval);
    }
    return {};
}

// The first time, also reads what the host will ask for. Later connections are to the same
// controller, so its data is still right.
std::expected<void, BluetoothError> PrepareNativeInput(ControllerConnection& connection,
                                                       bluetooth::InputReportKind kind,
                                                       const std::shared_ptr<ControllerLink>& link)
{
    std::shared_ptr<const protocol::ControllerData> newData;
    if (link->data.load() == nullptr)
    {
        auto data = connection.ReadControllerData();
        if (!data)
        {
            return std::unexpected(data.error());
        }
        std::println("Read {} of {} memory blocks from the controller.",
                     std::ranges::count_if(data->memory,
                                           [](const auto& block) { return block.has_value(); }),
                     data->memory.size());
        newData = std::make_shared<const protocol::ControllerData>(std::move(*data));
    }
    if (const auto motion = connection.EnableMotion(); !motion)
    {
        std::println("Warning: motion is unavailable ({}).", Describe(motion.error()));
    }
    const auto started = StartNativeInput(connection, kind, link);
    if (started && newData)
    {
        // Only now, because until a connection succeeds the next one may be to another controller.
        link->data = std::move(newData);
    }
    return started;
}

std::expected<void, std::string> CopyInput(const std::stop_token& stopToken,
                                           const bluetooth::DiscoveredController& controller,
                                           std::optional<diagnostic::DeviceSelector>& device,
                                           InputMode mode,
                                           const std::shared_ptr<ControllerLink>& link,
                                           const std::shared_ptr<core::MotionTracker>& tracker)
{
    auto connection = ControllerConnection::Open(controller, stopToken);
    if (!connection)
    {
        return std::unexpected(Describe(connection.error()));
    }
    // The host can change this at any time, so choose once. FollowHost notices a later change.
    const auto kind = SelectedKind(*link);
    const auto started = mode == InputMode::Native ? PrepareNativeInput(*connection, kind, link)
                                                   : StartRebuiltInput(*connection, link, tracker);
    if (!started)
    {
        return std::unexpected(Describe(started.error()));
    }
    std::println("Controller connected.");
    // From now on accept only this one. Another nearby must not take over if the link is lost.
    device = diagnostic::DeviceSelector{.address = controller.address, .lastByteOnly = false};
    const auto followed = FollowHost(stopToken, *connection, mode, kind, link);
    const bool lost = connection->WasDisconnected();
    connection->StopInput();
    link->input.Clear();
    link->reports.Clear();
    if (lost)
    {
        return std::unexpected("the controller disconnected");
    }
    return followed.transform_error([](const BluetoothError& error) { return Describe(error); });
}

void ConnectRepeatedly(const std::stop_token& stopToken,
                       std::optional<diagnostic::DeviceSelector> device, InputMode mode,
                       const std::shared_ptr<ControllerLink>& link)
{
    // Kept between connections, so that the orientation does not jump.
    const auto tracker = std::make_shared<core::MotionTracker>();
    bool prompt = true;
    while (!stopToken.stop_requested())
    {
        if (prompt)
        {
            std::println("Hold the controller's sync button until the lights sweep. If it is "
                         "paired with this PC, press any button instead.");
            prompt = false;
        }
        // Asked each time, because the user can turn Bluetooth on or change the adapter.
        const std::uint64_t ownAddress = bluetooth::AdapterAddress().value_or(0);
        const auto found = FindController(stopToken, device, ownAddress);
        if (found && !*found)
        {
            continue; // Keep waiting quietly.
        }
        const auto result = found
                                ? CopyInput(stopToken, **found, device, mode, link, tracker)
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

std::expected<void, std::string> RunControllerInput(
    const std::stop_token& stopToken, const std::optional<diagnostic::DeviceSelector>& device,
    InputMode mode, const std::shared_ptr<ControllerLink>& link)
{
    std::expected<void, std::string> result;
    // An exception must not leave this thread, because that would end the program.
    try
    {
        winrt::init_apartment();
        ConnectRepeatedly(stopToken, device, mode, link);
    }
    catch (const winrt::hresult_error& error)
    {
        result = std::unexpected("Bluetooth stopped: " + winrt::to_string(error.message()));
    }
    catch (const std::exception& error)
    {
        result = std::unexpected(std::string("Bluetooth stopped: ") + error.what());
    }
    link->input.Clear();
    link->reports.Clear();
    return result;
}

} // namespace switch2::emulation
