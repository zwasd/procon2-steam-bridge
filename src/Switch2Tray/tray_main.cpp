#include "single_instance.h"
#include "startup.h"
#include "tray.h"

#include <windows.h>

#include <sal.h>

#include <winrt/base.h>

#include <exception>
#include <expected>
#include <string>
#include <string_view>

namespace
{

// Starting the program again shows the copy that runs. False if that one has no window yet.
bool OpenOtherPanel()
{
    const HWND other = FindWindowW(switch2::tray::kTrayWindowClass, nullptr);
    if (other == nullptr)
    {
        return false;
    }
    DWORD process = 0;
    GetWindowThreadProcessId(other, &process);
    AllowSetForegroundWindow(process); // Otherwise the panel could open behind other windows.
    return PostMessageW(other, switch2::tray::kOpenPanelMessage, 0, 0) != FALSE;
}

std::expected<void, std::string> Run(HINSTANCE program, bool atSignIn)
{
    using switch2::tray::SingleInstance;
    const auto instance = SingleInstance::Acquire();
    if (!instance)
    {
        if (atSignIn || OpenOtherPanel())
        {
            return {};
        }
        return std::unexpected(std::string(switch2::tray::kAlreadyRunning));
    }
    return switch2::tray::RunTray(program, !atSignIn);
}

} // namespace

int WINAPI wWinMain(_In_ HINSTANCE program, _In_opt_ HINSTANCE /*unused*/, _In_ PWSTR arguments,
                    _In_ int /*show*/)
{
    // Without this it still works, but the menu can look blurred.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    std::expected<void, std::string> result;
    try
    {
        result = Run(program, std::wstring_view(arguments).contains(switch2::tray::kSignInOption));
    }
    catch (const winrt::hresult_error& error) // Not of type std::exception.
    {
        result = std::unexpected(winrt::to_string(error.message()));
    }
    catch (const std::exception& error)
    {
        result = std::unexpected(std::string(error.what()));
    }
    if (!result)
    {
        MessageBoxW(nullptr, winrt::to_hstring(result.error()).c_str(), L"Switch2Windows",
                    MB_OK | MB_ICONWARNING);
        return 1;
    }
    return 0;
}
