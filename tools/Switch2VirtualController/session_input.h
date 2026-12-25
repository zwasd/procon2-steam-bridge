#pragma once

#include "controller_link.h"
#include "server_options.h"

#include "switch2/core/controller_state.h"
#include "switch2/emulation/virtual_controller.h"

#include <chrono>

namespace switch2::emulation
{

// Presses each button in turn and moves the sticks.
[[nodiscard]] core::ControllerState DemoState(std::chrono::steady_clock::duration elapsed);

// Chooses the next input report. False if the host should wait, because there is nothing new.
// `start` is when the host connected.
[[nodiscard]] bool PrepareReport(VirtualController& controller, const Options& options,
                                 ControllerLink& link, std::chrono::steady_clock::time_point start,
                                 std::chrono::steady_clock::time_point now);

// Hands on what the host asked for.
void CopyRequests(VirtualController& controller, ControllerLink& link,
                  std::chrono::steady_clock::time_point now);

} // namespace switch2::emulation
