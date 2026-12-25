#pragma once

#include "controller_link.h"
#include "network.h"
#include "server_options.h"

namespace switch2::emulation
{

// Shows the virtual controller to one client, until it leaves or a stop is requested.
void Serve(const Socket& client, const Options& options, ControllerLink& link);

} // namespace switch2::emulation
