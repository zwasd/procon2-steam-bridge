#pragma once

#include "switch2/emulation/virtual_controller.h"
#include "switch2/sessions/controller_link.h"
#include "switch2/sessions/session_settings.h"

#include <chrono>

namespace switch2::sessions
{

// Whether the real controller is sending input. Always true if none is used.
[[nodiscard]] bool IsControllerConnected(const SessionSettings& settings,
                                         const ControllerLink& link,
                                         std::chrono::steady_clock::time_point now);

// Chooses the next input report. False if the host should wait, because there is nothing new.
// `start` is when the host connected.
[[nodiscard]] bool PrepareReport(emulation::VirtualController& controller,
                                 const SessionSettings& settings, ControllerLink& link,
                                 std::chrono::steady_clock::time_point start,
                                 std::chrono::steady_clock::time_point now);

// Hands on what the host asked for.
void CopyRequests(emulation::VirtualController& controller, ControllerLink& link,
                  std::chrono::steady_clock::time_point now);

} // namespace switch2::sessions
