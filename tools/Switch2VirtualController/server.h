#pragma once

#include "attach_schedule.h"
#include "controller_link.h"
#include "network.h"
#include "server_options.h"

namespace switch2::emulation
{

// Shows the virtual controller to one client, until it leaves or a stop is requested. If this
// program attached it, also ends once `schedule` says that the real controller is gone.
void Serve(const Socket& client, const Options& options, ControllerLink& link,
           AttachSchedule& schedule);

} // namespace switch2::emulation
