#include "switch2/sessions/controller_input.h"

#include "sound_player.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/bluetooth/controller_commands.h"
#include "switch2/bluetooth/scanner.h"
#include "switch2/bluetooth/types.h"
#include "switch2/common/console.h"
#include "switch2/common/selection.h"
#include "switch2/core/latest_rumble.h"
#include "switch2/core/motion_tracker.h"
#include "switch2/emulation/stick_scaling.h"
#include "switch2/protocol/controller_data.h"
#include "switch2/protocol/input_report.h"
#include "switch2/protocol/rumble.h"
#include "switch2/protocol/stick_calibration.h"
#include "switch2/sessions/controller_link.h"
#include "switch2/sessions/host_requests.h"
#include "switch2/sessions/session_status.h"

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
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

namespace switch2::sessions
{
namespace
{

using namespace std::chrono_literals;
using bluetooth::BluetoothError;
using bluetooth::ControllerConnection;
using common::Describe;

constexpr auto kRetryDelay = 2s;
constexpr auto kPowerInterval = 60s;
// Asking holds up rumble until it times out, so ask less often and then give up.
constexpr auto kPowerRetryInterval = 5min;
constexpr int kPowerAttempts = 3;

std::string Describe(const protocol::StickCalibration& calibration)
{
    const auto axis = [](const protocol::AxisCalibration& values) {
        return std::format("{} (-{}, +{})", values.centre, values.rangeBelow, values.rangeAbove);
    };
    return std::format("X {}, Y {}", axis(calibration.x), axis(calibration.y));
}

// Says nothing after a stop request, because the user asked for that.
void WarnAbout(SessionStatus& status, std::string_view what, const BluetoothError& error)
{
    if (error.code != bluetooth::BluetoothErrorCode::Stopped)
    {
        status.Warn(std::format("{} ({})", what, Describe(error)));
    }
}

// Nothing if it could not be read. The sticks still work then, but may rest slightly off centre.
std::optional<bluetooth::StickCalibrations> ReadCalibration(ControllerConnection& connection,
                                                            SessionStatus& status)
{
    const auto calibration = connection.Commands().ReadStickCalibration();
    if (!calibration)
    {
        WarnAbout(status, "using approximate stick calibration", calibration.error());
        return std::nullopt;
    }
    status.Inform(std::format("Stick calibration: left {}; right {}", Describe(calibration->left),
                              Describe(calibration->right)));
    return *calibration;
}

// Buttons and sticks still work if this fails.
bool EnableMotion(ControllerConnection& connection, SessionStatus& status)
{
    const auto motion = connection.Commands().EnableMotion();
    if (!motion)
    {
        WarnAbout(status, "motion is unavailable", motion.error());
    }
    return motion.has_value();
}

void StartMotion(ControllerConnection& connection, core::MotionTracker& tracker,
                 SessionStatus& status)
{
    tracker.Restart();
    tracker.SetRotationOffset({});
    if (!EnableMotion(connection, status))
    {
        return;
    }
    const auto offset = connection.Commands().ReadRotationOffset();
    if (!offset)
    {
        WarnAbout(status, "motion may drift", offset.error());
        return;
    }
    constexpr double kDegrees = 180.0 / std::numbers::pi;
    status.Inform(std::format("Motion offset: X {:.2f}, Y {:.2f}, Z {:.2f} degrees per second",
                              offset->at(0) * kDegrees, offset->at(1) * kDegrees,
                              offset->at(2) * kDegrees));
    tracker.SetRotationOffset(*offset);
}

// Finds a controller, passes on its input, and finds it again whenever the connection is lost.
class ControllerInput
{
  public:
    ControllerInput(std::stop_token stopToken, const std::optional<common::DeviceSelector>& device,
                    InputMode mode, std::shared_ptr<ControllerLink> link, ControllerSource source)
        : stopToken_(std::move(stopToken)), device_(device), mode_(mode), link_(std::move(link)),
          source_(std::move(source))
    {
    }

    // Returns once a stop is requested.
    void Run();

  private:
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
    [[nodiscard]] std::unique_ptr<SoundPlayer> StartPlayer(ControllerConnection& connection) const;
    void EndSound(ControllerConnection& connection, std::unique_ptr<SoundPlayer>& player) const;
    [[nodiscard]] bool UpdatePower(ControllerConnection& connection) const;
    void WaitBeforeRetry() const;

    std::stop_token stopToken_;
    std::optional<common::DeviceSelector> device_;
    InputMode mode_;
    std::shared_ptr<ControllerLink> link_;
    ControllerSource source_;
    // Kept between connections, so that the orientation does not jump.
    std::shared_ptr<core::MotionTracker> tracker_ = std::make_shared<core::MotionTracker>();
};

// Empty if no controller was ready during this scan.
std::expected<std::optional<bluetooth::DiscoveredController>, std::string> ScanOnce(
    const std::stop_token& stopToken, const std::optional<common::DeviceSelector>& device)
{
    // Asked each time, because the user can turn Bluetooth on or change the adapter.
    const std::uint64_t ownAddress = bluetooth::AdapterAddress().value_or(0);
    const auto found = bluetooth::ScanForControllers(
        common::ScanUntilReady(common::IsProControllerReady, device, ownAddress), stopToken);
    if (!found)
    {
        return std::unexpected(Describe(found.error()));
    }
    std::vector<bluetooth::DiscoveredController> ready;
    for (const auto& controller : found->controllers)
    {
        if (common::IsProControllerReady(controller, device, ownAddress))
        {
            ready.push_back(controller);
        }
    }
    if (ready.empty())
    {
        return std::nullopt;
    }
    return common::ChooseController(ready, device, ownAddress).transform([](const auto& chosen) {
        return std::optional(chosen);
    });
}

std::expected<void, BluetoothError> ControllerInput::StartRebuilt(
    ControllerConnection& connection) const
{
    const auto calibration = ReadCalibration(connection, link_->status);
    StartMotion(connection, *tracker_, link_->status);
    // Only for the user to see, so nothing depends on it.
    link_->status.SetFirmware(connection.Commands().ReadFirmwareVersion().value_or(""));
    // Shared, because the callback may outlive this object by a moment.
    return connection.StartInput(
        protocol::InputReportKind::Common,
        [link = link_, tracker = tracker_, calibration](const bluetooth::InputReport& report) {
            if (auto state = protocol::ParseCommonInputReport(report.data); state)
            {
                if (calibration)
                {
                    state->leftStick = emulation::ScaleStick(state->leftStick, calibration->left);
                    state->rightStick =
                        emulation::ScaleStick(state->rightStick, calibration->right);
                }
                link->status.CountReport(state->batteryMillivolts, report.receivedAt);
                tracker->Add(state->motion);
                state->motion.rotation = tracker->State().rotation;
                link->input.Update({.input = *state, .motion = tracker->State()},
                                   report.receivedAt);
                link->inputArrived.Signal();
                link->hasHeadphones = state->IsPressed(protocol::Button::Headset);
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
        link_->status.Inform(
            std::format("Read {} of {} memory blocks from the controller.",
                        std::ranges::count_if(data->memory,
                                              [](const auto& block) { return block.has_value(); }),
                        data->memory.size()));
        newData = std::make_shared<const protocol::ControllerData>(std::move(*data));
    }
    EnableMotion(connection, link_->status);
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
        link_->status.Warn("the controller refused the full report rate");
    }
    return started;
}

// Nothing if the controller refused. The user can then ask for it again.
std::unique_ptr<SoundPlayer> ControllerInput::StartPlayer(ControllerConnection& connection) const
{
    const auto started =
        connection.PrepareSound().and_then([&] { return connection.Commands().StartSound(); });
    if (!started)
    {
        WarnAbout(link_->status, "headphone sound failed", started.error());
        link_->wantsSound = false;
        return nullptr;
    }
    return std::make_unique<SoundPlayer>(connection, link_);
}

void ControllerInput::EndSound(ControllerConnection& connection,
                               std::unique_ptr<SoundPlayer>& player) const
{
    player.reset(); // Waits until the sound has faded out.
    // Also after a failed start, which may have turned the output on.
    if (const auto stopped = connection.FinalCommands().StopSound();
        !stopped && !connection.WasDisconnected())
    {
        WarnAbout(link_->status, "the headphone output stayed on", stopped.error());
    }
}

// For the user to see, and for the low battery warning. False if the controller did not say.
bool ControllerInput::UpdatePower(ControllerConnection& connection) const
{
    const auto report = connection.ReceiveProReport();
    const auto power = report ? protocol::ParsePowerState(*report) : std::nullopt;
    if (power)
    {
        link_->status.SetPower(*power);
    }
    return power.has_value();
}

// Passes on what the host asks for, until a stop is requested or the connection is lost, and then
// ends any vibration and sound. `kind` is the report that the controller already sends.
std::expected<void, BluetoothError> ControllerInput::FollowHost(
    ControllerConnection& connection, protocol::InputReportKind kind) const
{
    HostRequests requests(mode_, kind);
    std::unique_ptr<SoundPlayer> player;
    bool warned = false;
    auto nextPower = std::chrono::steady_clock::now();
    int powerFailures = 0; // In a row.
    while (!connection.WasDisconnected())
    {
        const auto now = std::chrono::steady_clock::now();
        link_->status.InformAboutInput(now);
        if (player && player->HasFailed())
        {
            link_->wantsSound = false;
        }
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
                WarnAbout(link_->status, "rumble failed", sent.error());
            }
        }
        else if (const auto* const set = std::get_if<SetLights>(&request))
        {
            if (const auto shown = connection.Commands().SetPlayerLights(set->lights); !shown)
            {
                WarnAbout(link_->status, "player lights failed", shown.error());
            }
        }
        else if (const auto* const selected = std::get_if<SelectReport>(&request))
        {
            if (const auto started = ForwardReports(connection, selected->kind); !started)
            {
                return started;
            }
        }
        else if (std::holds_alternative<StartSound>(request))
        {
            player = StartPlayer(connection);
        }
        else if (std::holds_alternative<StopSound>(request))
        {
            EndSound(connection, player);
        }
        else if (powerFailures < kPowerAttempts && now >= nextPower) // Nothing more urgent.
        {
            powerFailures = UpdatePower(connection) ? 0 : powerFailures + 1;
            nextPower = now + (powerFailures == 0 ? kPowerInterval : kPowerRetryInterval);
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
    link_->status.Inform("Controller connected.");
    link_->status.SetState(SessionState::Connected);
    source_.connected();
    // From now on accept only this one. Another nearby must not take over if the link is lost.
    device_ = common::DeviceSelector{.address = controller.address, .lastByteOnly = false};
    const auto followed = FollowHost(*connection, kind);
    const bool lost = connection->WasDisconnected();
    connection->StopInput();
    link_->hasHeadphones = false;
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
            link_->status.Inform("Hold the controller's sync button until the lights sweep. If it "
                                 "is paired with this PC, press any button instead.");
        }
        const auto found = source_.find(stopToken_, device_);
        if (found && !*found)
        {
            continue; // Keep waiting quietly.
        }
        auto result = std::expected<void, std::string>(std::unexpected(found.error_or("")));
        if (found)
        {
            link_->status.SetState(SessionState::Connecting);
            try
            {
                result = Use(**found);
            }
            catch (...)
            {
                source_.ended(); // Otherwise the shared scan would wait for this one forever.
                throw;
            }
            source_.ended();
            link_->status.SetState(SessionState::Waiting);
        }
        if (!result && !stopToken_.stop_requested())
        {
            link_->status.Report(result.error());
            prompt = true;
            WaitBeforeRetry();
        }
    }
}

} // namespace

ControllerSource OwnScan()
{
    return {.find = ScanOnce, .connected = [] {}, .ended = [] {}};
}

std::expected<void, std::string> RunControllerInput(
    const std::stop_token& stopToken, const std::optional<common::DeviceSelector>& device,
    InputMode mode, const std::shared_ptr<ControllerLink>& link, ControllerSource source)
{
    std::expected<void, std::string> result;
    // An exception must not leave this thread, because that would end the program.
    try
    {
        winrt::init_apartment();
        ControllerInput(stopToken, device, mode, link, std::move(source)).Run();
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

} // namespace switch2::sessions
