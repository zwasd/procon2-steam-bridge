#pragma once

#include "switch2/core/controller_state.h"

#include <chrono>

namespace switch2::cli
{

// Presses each button in turn and moves the sticks.
[[nodiscard]] core::ControllerState DemoState(std::chrono::steady_clock::duration elapsed);

} // namespace switch2::cli
