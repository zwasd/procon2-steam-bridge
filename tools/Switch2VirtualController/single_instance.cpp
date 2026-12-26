#include "single_instance.h"

#include <windows.h>

#include <optional>
#include <utility>

namespace switch2::emulation
{

std::optional<SingleInstance> SingleInstance::Acquire()
{
    // "Local" means this sign-in session, so another user can run their own copy.
    const HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\Switch2Windows");
    const DWORD error = GetLastError();
    if (mutex == nullptr)
    {
        return std::nullopt; // Probably held by a copy that runs as administrator.
    }
    SingleInstance instance(mutex);
    if (error == ERROR_ALREADY_EXISTS)
    {
        return std::nullopt;
    }
    return instance;
}

SingleInstance::SingleInstance(void* mutex) : mutex_(mutex) {}

SingleInstance::~SingleInstance()
{
    if (mutex_ != nullptr)
    {
        CloseHandle(mutex_);
    }
}

SingleInstance::SingleInstance(SingleInstance&& other) noexcept
    : mutex_(std::exchange(other.mutex_, nullptr))
{
}

} // namespace switch2::emulation
