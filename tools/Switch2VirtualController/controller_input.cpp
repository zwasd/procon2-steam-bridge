#include "controller_input.h"

#include "console.h"
#include "controller_link.h"
#include "host_requests.h"
#include "selection.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/bluetooth/controller_commands.h"
#include "switch2/bluetooth/scanner.h"
#include "switch2/bluetooth/types.h"
#include "switch2/core/latest_rumble.h"
#include "switch2/core/motion_tracker.h"
#include "switch2/emulation/stick_scaling.h"
#include "switch2/protocol/controller_data.h"
#include "switch2/protocol/input_report.h"
#include "switch2/protocol/rumble.h"
#include "switch2/protocol/stick_calibration.h"

#include <windows.h>

#include <winrt/base.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <expected>
#include <format>
#include <memory>
#include <numbers>
#include <optional>
#include <print>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

namespace switch2::emulation
{
namespace
{

using namespace std::chrono_literals;
using bluetooth::BluetoothError;
using bluetooth::ControllerConnection;
using tools::Describe;

constexpr auto kRetryDelay = 2s;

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
    const auto calibration = connection.Commands().ReadStickCalibration();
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
bool EnableMotion(ControllerConnection& connection)
{
    const auto motion = connection.Commands().EnableMotion();
    if (!motion)
    {
        std::println("Warning: motion is unavailable ({}).", Describe(motion.error()));
    }
    return motion.has_value();
}

void StartMotion(ControllerConnection& connection, core::MotionTracker& tracker)
{
    tracker.Restart();
    tracker.SetRotationOffset({});
    if (!EnableMotion(connection))
    {
        return;
    }
    const auto offset = connection.Commands().ReadRotationOffset();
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

// Finds a controller, passes on its input, and finds it again whenever the connection is lost.
class ControllerInput
{
  public:
    ControllerInput(std::stop_token stopToken, const std::optional<tools::DeviceSelector>& device,
                    InputMode mode, std::shared_ptr<ControllerLink> link)
        : stopToken_(std::move(stopToken)), device_(device), mode_(mode), link_(std::move(link))
    {
    }

    // Returns once a stop is requested.
    void Run();

  private:
    // Empty if no controller was ready during this scan.
    [[nodiscard]] std::expected<std::optional<bluetooth::DiscoveredController>, std::string> Find()
        const;
    // Returns when a stop is requested. The error says why it ended before that.
    [[nodiscard]] std::expected<void, std::string> Use(
        const bluetooth::DiscoveredController& controller);

    [[nodiscard]] std::expected<void, BluetoothError> StartRebuilt(
        ControllerConnection& connection) const;
    [[nodiscard]] std::expected<void, BluetoothError> StartNative(
        ControllerConnection& connection, protocol::InputReportKind kind) const;
    [[nodiscard]] std::expected<void, BluetoothError> ForwardReports(
        ControllerConnection& connection, protocol::InputReportKind kind) const;
    [[nodiscard]] std::expected<void, BluetoothError> FollowHost(
        ControllerConnection& connection, protocol::InputReportKind kind) const;
    void WaitBeforeRetry() const;

    std::stop_token stopToken_;
    std::optional<tools::DeviceSelector> device_;
    InputMode mode_;
    std::shared_ptr<ControllerLink> link_;
    // Kept between connections, so that the orientation does not jump.
    std::shared_ptr<core::MotionTracker> tracker_ = std::make_shared<core::MotionTracker>();
};

std::expected<std::optional<bluetooth::DiscoveredController>, std::string> ControllerInput::Find()
    const
{
    // Asked each time, because the user can turn Bluetooth on or change the adapter.
    const std::uint64_t ownAddress = bluetooth::AdapterAddress().value_or(0);
    const auto found = bluetooth::ScanForControllers(
        tools::ScanUntilReady(tools::IsProControllerReady, device_, ownAddress), stopToken_);
    if (!found)
    {
        return std::unexpected(Describe(found.error()));
    }
    std::vector<bluetooth::DiscoveredController> ready;
    for (const auto& controller : found->controllers)
    {
        if (tools::IsProControllerReady(controller, device_, ownAddress))
        {
            ready.push_back(controller);
        }
    }
    if (ready.empty())
    {
        return std::nullopt;
    }
    return tools::ChooseController(ready, device_, ownAddress).transform([](const auto& chosen) {
        return std::optional(chosen);
    });
}

std::expected<void, BluetoothError> ControllerInput::StartRebuilt(
    ControllerConnection& connection) const
{
    const auto calibration = ReadCalibration(connection);
    StartMotion(connection, *tracker_);
    // Shared, because the callback may outlive this object by a moment.
    return connection.StartInput(
        protocol::InputReportKind::Common,
        [link = link_, tracker = tracker_, calibration](const bluetooth::InputReport& report) {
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

// The first time, also reads what the host will ask for. Later connections are to the same
// controller, so its data is still right.
std::expected<void, BluetoothError> ControllerInput::StartNative(
    ControllerConnection& connection, protocol::InputReportKind kind) const
{
    std::shared_ptr<const protocol::ControllerData> newData;
    if (link_->data.load() == nullptr)
    {
        auto data = connection.Commands().ReadControllerData();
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
    EnableMotion(connection);
    const auto started = ForwardReports(connection, kind);
    if (started && newData)
    {
        // Only now, because until a connection succeeds the next one may be to another controller.
        link_->data = std::move(newData);
    }
    return started;
}

std::expected<void, BluetoothError> ControllerInput::ForwardReports(
    ControllerConnection& connection, protocol::InputReportKind kind) const
{
    const auto started =
        connection.StartInput(kind, [link = link_, kind](bluetooth::InputReport report) {
            link->reports.Push({.kind = kind, .body = std::move(report.data)}, report.receivedAt);
        });
    if (started && !connection.ReportRateAccepted())
    {
        std::println("Warning: the controller refused the full report rate.");
    }
    return started;
}

// Passes on what the host asks for, until a stop is requested or the connection is lost, and then
// ends any vibration. `kind` is the report that the controller already sends.
std::expected<void, BluetoothError> ControllerInput::FollowHost(
    ControllerConnection& connection, protocol::InputReportKind kind) const
{
    HostRequests requests(mode_, kind);
    bool warned = false;
    while (!connection.WasDisconnected())
    {
        const auto now = std::chrono::steady_clock::now();
        const auto request = requests.Next(*link_, now, stopToken_.stop_requested());
        if (std::holds_alternative<Finished>(request))
        {
            break;
        }
        if (const auto* const rumble = std::get_if<protocol::RumbleReport>(&request))
        {
            const auto sent = connection.SendRumble(*rumble);
            if (!sent && !std::exchange(warned, true) && !connection.WasDisconnected())
            {
                std::println("Warning: rumble failed ({}).", Describe(sent.error()));
            }
        }
        else if (const auto* const set = std::get_if<SetLights>(&request))
        {
            if (const auto shown = connection.Commands().SetPlayerLights(set->lights); !shown)
            {
                std::println("Warning: player lights failed ({}).", Describe(shown.error()));
            }
        }
        else if (const auto* const selected = std::get_if<SelectReport>(&request))
        {
            if (const auto started = ForwardReports(connection, selected->kind); !started)
            {
                return started;
            }
        }
        std::this_thread::sleep_until(now + core::RumbleSequence::kInterval);
    }
    return {};
}

std::expected<void, std::string> ControllerInput::Use(
    const bluetooth::DiscoveredController& controller)
{
    auto connection = ControllerConnection::Open(controller, stopToken_);
    if (!connection)
    {
        return std::unexpected(Describe(connection.error()));
    }
    // The host can change this at any time, so choose once. FollowHost notices a later change.
    const auto kind = link_->selectedReport.load();
    const auto started =
        mode_ == InputMode::Native ? StartNative(*connection, kind) : StartRebuilt(*connection);
    if (!started)
    {
        return std::unexpected(Describe(started.error()));
    }
    std::println("Controller connected.");
    // From now on accept only this one. Another nearby must not take over if the link is lost.
    device_ = tools::DeviceSelector{.address = controller.address, .lastByteOnly = false};
    const auto followed = FollowHost(*connection, kind);
    const bool lost = connection->WasDisconnected();
    connection->StopInput();
    link_->input.Clear();
    link_->reports.Clear();
    if (lost)
    {
        return std::unexpected("the controller disconnected");
    }
    return followed.transform_error([](const BluetoothError& error) { return Describe(error); });
}

void ControllerInput::WaitBeforeRetry() const
{
    const auto end = std::chrono::steady_clock::now() + kRetryDelay;
    while (!stopToken_.stop_requested() && std::chrono::steady_clock::now() < end)
    {
        std::this_thread::sleep_for(50ms);
    }
}

void ControllerInput::Run()
{
    bool prompt = true;
    while (!stopToken_.stop_requested())
    {
        if (std::exchange(prompt, false))
        {
            std::println("Hold the controller's sync button until the lights sweep. If it is "
                         "paired with this PC, press any button instead.");
        }
        const auto found = Find();
        if (found && !*found)
        {
            continue; // Keep waiting quietly.
        }
        const auto result =
            found ? Use(**found) : std::expected<void, std::string>(std::unexpected(found.error()));
        if (!result && !stopToken_.stop_requested())
        {
            std::println("Controller: {}.", result.error());
            prompt = true;
            WaitBeforeRetry();
        }
    }
}

} // namespace

std::expected<void, std::string> RunControllerInput(
    const std::stop_token& stopToken, const std::optional<tools::DeviceSelector>& device,
    InputMode mode, const std::shared_ptr<ControllerLink>& link)
{
    std::expected<void, std::string> result;
    // An exception must not leave this thread, because that would end the program.
    try
    {
        winrt::init_apartment();
        ControllerInput(stopToken, device, mode, link).Run();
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
