#pragma once

#include "selection.h"

#include "switch2/core/latest_input.h"
#include "switch2/core/latest_rumble.h"
#include "switch2/core/raw_input_queue.h"
#include "switch2/protocol/controller_data.h"
#include "switch2/protocol/input_report.h"

#include <atomic>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>

namespace switch2::emulation
{

enum class InputMode : std::uint8_t
{
    // Forwards the controller's own reports, calibration and serial number. SDL ignores most of the
    // motion data in these, because over Bluetooth it has a form that only the console understands.
    Native,
    // Builds new reports from the common one, with a made-up calibration and serial number.
    Rebuilt,
};

// Shared between the Bluetooth thread and the one that serves the host.
struct ControllerLink
{
    // From the controller to the host. Only the one for the current mode is used.
    core::RawInputQueue reports;
    core::LatestInput input;
    // Set once, on the first connection. Later ones accept only the same controller.
    std::atomic<std::shared_ptr<const protocol::ControllerData>> data;

    // From the host to the controller.
    core::LatestRumble rumble;
    std::atomic<protocol::InputReportKind> selectedReport{protocol::InputReportKind::ProController};
    std::atomic<std::uint8_t> playerLights{0x01};
};

// Connects to a controller and keeps `link` up to date, until a stop is requested. If the
// connection is lost, waits for the same controller to come back.
// The error says why it had to give up before that.
[[nodiscard]] std::expected<void, std::string> RunControllerInput(
    const std::stop_token& stopToken, const std::optional<diagnostic::DeviceSelector>& device,
    InputMode mode, const std::shared_ptr<ControllerLink>& link);

} // namespace switch2::emulation
