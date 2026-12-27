#pragma once

#include "switch2/core/motion_tracker.h"
#include "switch2/protocol/input_report.h"

namespace switch2::core
{

struct ControllerState
{
    protocol::CommonInputReport input;
    MotionState motion;
};

} // namespace switch2::core
