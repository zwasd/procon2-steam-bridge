#include "switch2/common/console.h"

#include "switch2/bluetooth/types.h"

#include <windows.h>

#include <cstdio>
#include <exception>
#include <format>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace switch2::common
{
namespace
{

BOOL WINAPI HandleConsoleEvent(DWORD event)
{
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT)
    {
        return FALSE;
    }
    return StopSource().request_stop() ? TRUE : FALSE;
}

} // namespace

std::stop_source& StopSource()
{
    static std::stop_source source;
    return source;
}

bool StopRequested()
{
    return StopSource().stop_requested();
}

void HandleCtrlC()
{
    if (SetConsoleCtrlHandler(HandleConsoleEvent, TRUE) == FALSE)
    {
        std::println(stderr, "Warning: Ctrl+C will not stop cleanly.");
    }
}

std::string Describe(const bluetooth::BluetoothError& error)
{
    return std::format("{}: {}", bluetooth::ToString(error.code), error.detail);
}

int RunMain(std::span<char* const> programArguments,
            int (*run)(std::span<const std::string_view> arguments)) noexcept
{
    try
    {
        const std::vector<std::string_view> arguments(programArguments.begin() + 1,
                                                      programArguments.end());
        return run(arguments);
    }
    catch (const std::exception& error)
    {
        static_cast<void>(std::fputs(error.what(), stderr));
    }
    catch (...)
    {
        static_cast<void>(std::fputs("Unexpected error", stderr));
    }
    return 1;
}

} // namespace switch2::common
