#pragma once

#include "selection.h"

#include "switch2/core/latest_input.h"
#include "switch2/core/latest_rumble.h"

#include <memory>
#include <optional>
#include <stop_token>

namespace switch2::emulation
{

// Connects to a controller, copies its state to `input` and plays `rumble` on it, until a stop is
// requested. If the connection is lost, waits for the controller to be in pairing mode again.
void RunControllerInput(const std::stop_token& stopToken,
                        const std::optional<diagnostic::DeviceSelector>& device,
                        const std::shared_ptr<core::LatestInput>& input,
                        const core::LatestRumble& rumble);

} // namespace switch2::emulation
