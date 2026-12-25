#pragma once

#include "controller_link.h"
#include "selection.h"

#include <expected>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>

namespace switch2::emulation
{

// Connects to a controller and keeps `link` up to date, until a stop is requested. If the
// connection is lost, waits for the same controller to come back.
// The error says why it had to give up before that.
[[nodiscard]] std::expected<void, std::string> RunControllerInput(
    const std::stop_token& stopToken, const std::optional<tools::DeviceSelector>& device,
    InputMode mode, const std::shared_ptr<ControllerLink>& link);

} // namespace switch2::emulation
