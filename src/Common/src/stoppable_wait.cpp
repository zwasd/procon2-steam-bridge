#include "switch2/common/stoppable_wait.h"

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <stop_token>

namespace switch2::common
{

void WaitFor(std::chrono::milliseconds time, const std::stop_token& stopToken)
{
    std::mutex mutex;
    std::condition_variable_any never;
    std::unique_lock lock(mutex);
    never.wait_for(lock, stopToken, time, [] { return false; });
}

} // namespace switch2::common
