#pragma once

#include "switch2/core/latest_input.h"
#include "switch2/core/latest_rumble.h"
#include "switch2/core/raw_input_queue.h"
#include "switch2/protocol/controller_data.h"
#include "switch2/protocol/input_report.h"
#include "switch2/sessions/session_status.h"
#include "switch2/sessions/wake_event.h"

#include <atomic>
#include <cstdint>
#include <memory>

namespace switch2::sessions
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
    WakeEvent inputArrived; // Signalled after `input` changes.
    // Set once, on the first connection. Later ones accept only the same controller.
    std::atomic<std::shared_ptr<const protocol::ControllerData>> data;

    // From the host to the controller.
    core::LatestRumble rumble;
    std::atomic<protocol::InputReportKind> selectedReport{protocol::InputReportKind::ProController};
    std::atomic<std::uint8_t> playerLights{0x01};

    // The PC's sound, for the controller's headphone jack. The user decides the first two.
    std::atomic<bool> wantsSound;
    std::atomic<unsigned> volume; // See switch2/audio/volume.h.
    std::atomic<bool> hasHeadphones;

    // From both threads to the user.
    SessionStatus status;
};

} // namespace switch2::sessions
