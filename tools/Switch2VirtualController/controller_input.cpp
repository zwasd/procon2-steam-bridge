#include "controller_input.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/bluetooth/scanner.h"
#include "switch2/emulation/stick_scaling.h"

#include <windows.h>

#include <winrt/base.h>

#include <chrono>
#include <exception>
#include <expected>
#include <format>
#include <print>
#include <string>
#include <thread>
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
                 return diagnostic::IsReadyToConnect(candidate, device);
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
        if (diagnostic::IsReadyToConnect(controller, device))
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

std::expected<void, std::string> CopyInput(const std::stop_token& stopToken,
                                           const bluetooth::DiscoveredController& controller,
                                           const std::shared_ptr<core::LatestInput>& input)
{
    auto connection = ControllerConnection::Open(controller, stopToken);
    if (!connection)
    {
        return std::unexpected(Describe(connection.error()));
    }
    const auto calibration = ReadCalibration(*connection);
    // Shared, because the callback may outlive this function by a moment.
    const auto started = connection->StartInput(
        bluetooth::InputReportKind::Common,
        [input, calibration](const bluetooth::InputReport& report) {
            if (auto state = protocol::ParseCommonInputReport(report.data); state)
            {
                if (calibration)
                {
                    state->leftStick = ScaleStick(state->leftStick, calibration->left);
                    state->rightStick = ScaleStick(state->rightStick, calibration->right);
                }
                input->Update(*state, report.receivedAt);
            }
        });
    if (!started)
    {
        return std::unexpected(Describe(started.error()));
    }
    std::println("Controller connected.");
    while (!stopToken.stop_requested() && !connection->WasDisconnected())
    {
        std::this_thread::sleep_for(50ms);
    }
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
                       const std::optional<diagnostic::DeviceSelector>& device,
                       const std::shared_ptr<core::LatestInput>& input)
{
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
                                ? CopyInput(stopToken, **found, input)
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
                        const std::shared_ptr<core::LatestInput>& input)
{
    // An exception must not leave this thread, because that would end the program.
    try
    {
        winrt::init_apartment();
        ConnectRepeatedly(stopToken, device, input);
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
