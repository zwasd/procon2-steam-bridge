#pragma once

#include "switch2/core/controller_state.h"
#include "switch2/emulation/virtual_controller.h"
#include "switch2/sessions/controller_link.h"
#include "switch2/sessions/server_options.h"

#include <chrono>

namespace switch2::sessions
{

// Presses each button in turn and moves the sticks.
[[nodiscard]] core::ControllerState DemoState(std::chrono::steady_clock::duration elapsed);

// Whether the real controller is sending input. Always true if none is used.
[[nodiscard]] bool IsControllerConnected(const Options& options, const ControllerLink& link,
                                         std::chrono::steady_clock::time_point now);

// Chooses the next input report. False if the host should wait, because there is nothing new.
// `start` is when the host connected.
[[nodiscard]] bool PrepareReport(emulation::VirtualController& controller, const Options& options,
                                 ControllerLink& link, std::chrono::steady_clock::time_point start,
                                 std::chrono::steady_clock::time_point now);

// Hands on what the host asked for.
void CopyRequests(emulation::VirtualController& controller, ControllerLink& link,
                  std::chrono::steady_clock::time_point now);

} // namespace switch2::sessions
