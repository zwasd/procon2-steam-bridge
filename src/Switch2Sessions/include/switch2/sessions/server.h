#pragma once

#include "switch2/sessions/controller_link.h"
#include "switch2/sessions/network.h"
#include "switch2/sessions/session_settings.h"

#include <expected>
#include <stop_token>
#include <string>

namespace switch2::sessions
{

// Shows the virtual controller to one client after another, until a stop is requested. If the
// settings say so, attaches it to Windows while the real controller is connected.
[[nodiscard]] std::expected<void, std::string> ServeClients(const Socket& listener,
                                                            const SessionSettings& settings,
                                                            ControllerLink& link,
                                                            const std::stop_token& stopToken);

} // namespace switch2::sessions
