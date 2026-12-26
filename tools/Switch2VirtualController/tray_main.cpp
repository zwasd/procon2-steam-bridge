#include "single_instance.h"
#include "tray.h"

#include <windows.h>

#include <sal.h>

#include <winrt/base.h>

#include <exception>
#include <expected>
#include <string>

namespace
{

std::expected<void, std::string> Run(HINSTANCE program)
{
    using switch2::emulation::SingleInstance;
    const auto instance = SingleInstance::Acquire();
    if (!instance)
    {
        return std::unexpected(std::string(switch2::emulation::kAlreadyRunning));
    }
    return switch2::emulation::RunTray(program);
}

} // namespace

int WINAPI wWinMain(_In_ HINSTANCE program, _In_opt_ HINSTANCE /*unused*/, _In_ PWSTR /*arguments*/,
                    _In_ int /*show*/)
{
    // Without this it still works, but the menu can look blurred.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    std::expected<void, std::string> result;
    try
    {
        result = Run(program);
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
