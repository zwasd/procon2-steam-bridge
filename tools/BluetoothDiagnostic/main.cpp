#include "commands.h"
#include "find_controller.h"
#include "options.h"

#include "switch2/common/console.h"

#include <winrt/base.h>

#include <cstddef>
#include <cstdio>
#include <expected>
#include <print>
#include <span>
#include <string_view>

namespace switch2::diagnostic
{
namespace
{

Result Execute(const Options& options)
{
    try
    {
        switch (options.command)
        {
        case Command::Scan:
            return Scan(options);
        case Command::Inspect:
            return Inspect(options);
        case Command::Capture:
            return Capture(options);
        case Command::Rumble:
            return Rumble(options);
        case Command::Battery:
            return Battery(options);
        case Command::Sound:
            return Sound(options);
        case Command::Pair:
            return Pair(options);
        case Command::Help:
            break;
        }
        return {};
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(winrt::to_string(error.message()));
    }
}

int RunFromArguments(std::span<const std::string_view> arguments)
{
    const auto options = ParseOptions(arguments);
    if (!options)
    {
        std::println(stderr, "Error: {}\n\n{}", options.error(), kUsage);
        return 2;
    }
    if (options->command == Command::Help)
    {
        std::print("{}", kUsage);
        return 0;
    }

    winrt::init_apartment();
    common::HandleCtrlC();
    const Result result = Execute(*options);
    if (!result)
    {
        std::println(stderr, "Error: {}", result.error());
        return 1;
    }
    return 0;
}

} // namespace
} // namespace switch2::diagnostic

int main(int argc, char* argv[])
{
    return switch2::common::RunMain(std::span(argv, static_cast<std::size_t>(argc)),
                                    switch2::diagnostic::RunFromArguments);
}
