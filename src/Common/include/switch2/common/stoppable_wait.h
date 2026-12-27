#pragma once

#include <chrono>
#include <stop_token>

namespace switch2::common
{

// Returns early if a stop is requested.
void WaitFor(std::chrono::milliseconds time, const std::stop_token& stopToken);

} // namespace switch2::common
