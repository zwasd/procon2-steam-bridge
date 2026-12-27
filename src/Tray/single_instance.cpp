#include "single_instance.h"

#include <windows.h>

#include <winrt/base.h>

#include <optional>
#include <utility>

namespace switch2::tray
{

std::optional<SingleInstance> SingleInstance::Acquire()
{
    // "Local" means this sign-in session, so another user can run their own copy.
    winrt::handle mutex(CreateMutexW(nullptr, FALSE, L"Local\\ProCon2SteamBridge"));
    const DWORD error = GetLastError();
    if (!mutex)
    {
        return std::nullopt; // Probably held by a copy that runs as administrator.
    }
    if (error == ERROR_ALREADY_EXISTS)
    {
        return std::nullopt;
    }
    return SingleInstance(std::move(mutex));
}

} // namespace switch2::tray
