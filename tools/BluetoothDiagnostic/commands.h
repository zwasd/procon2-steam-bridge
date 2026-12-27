#pragma once

#include "find_controller.h"
#include "options.h"

namespace switch2::diagnostic
{

// One function for each command, in a file of its own. The error is a message for the user.
[[nodiscard]] Result Scan(const Options& options);
[[nodiscard]] Result Inspect(const Options& options);
[[nodiscard]] Result Capture(const Options& options);
[[nodiscard]] Result Rumble(const Options& options);
[[nodiscard]] Result Battery(const Options& options);
[[nodiscard]] Result Sound(const Options& options);
[[nodiscard]] Result Pair(const Options& options);

} // namespace switch2::diagnostic
