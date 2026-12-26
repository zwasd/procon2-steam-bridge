#pragma once

#include "switch2/bluetooth/types.h"
#include "switch2/common/selection.h"
#include "switch2/sessions/controller_link.h"

#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>

namespace switch2::sessions
{

// How to find the controller to connect to.
struct ControllerSource
{
    // Waits for a controller that is ready. Empty if there was none for a while.
    std::function<std::expected<std::optional<bluetooth::DiscoveredController>, std::string>(
        const std::stop_token& stopToken, const std::optional<common::DeviceSelector>& device)>
        find;
    // Called when the controller has connected.
    std::function<void()> connected;
    // Called once after each successful search, when the attempt has failed or the connection
    // ended.
    std::function<void()> ended;
};

// Scans for one controller at a time, so use it only if nothing else scans.
[[nodiscard]] ControllerSource OwnScan();

// Connects to a controller and keeps `link` up to date, until a stop is requested. If the
// connection is lost, waits for the same controller to come back.
// The error says why it had to give up before that.
[[nodiscard]] std::expected<void, std::string> RunControllerInput(
    const std::stop_token& stopToken, const std::optional<common::DeviceSelector>& device,
    InputMode mode, const std::shared_ptr<ControllerLink>& link, ControllerSource source);

} // namespace switch2::sessions
