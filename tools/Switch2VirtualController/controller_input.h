#pragma once

#include "selection.h"

#include "switch2/core/latest_input.h"

#include <memory>
#include <optional>
#include <stop_token>

namespace switch2::emulation
{

// Connects to a controller and copies its state to `input` until a stop is requested. If the
// connection is lost, waits for the controller to be in pairing mode again.
void RunControllerInput(const std::stop_token& stopToken,
                        const std::optional<diagnostic::DeviceSelector>& device,
                        const std::shared_ptr<core::LatestInput>& input);

} // namespace switch2::emulation
