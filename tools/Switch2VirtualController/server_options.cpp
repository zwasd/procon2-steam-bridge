#include "server_options.h"

#include "controller_link.h"
#include "selection.h"

#include <charconv>
#include <cstddef>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

namespace switch2::emulation
{

std::expected<Options, std::string> ParseOptions(std::span<const std::string_view> arguments)
{
    Options options;
    for (std::size_t i = 0; i < arguments.size(); ++i)
    {
        const std::string_view name = arguments[i];
        if (name == "--demo")
        {
            options.demo = true;
        }
        else if (name == "--bluetooth")
        {
            options.bluetooth = true;
        }
        else if (name == "--attach")
        {
            options.attach = true;
        }
        else if (name == "--native-input")
        {
            options.mode = InputMode::Native;
        }
        else if (name == "--device" && i + 1 < arguments.size())
        {
            const auto device = tools::ParseDeviceSelector(arguments[++i]);
            if (!device)
            {
                return std::unexpected(device.error());
            }
            options.device = *device;
            options.bluetooth = true;
        }
        else if (name == "--help" || name == "-h" || name == "help")
        {
            options.help = true;
        }
        else if (name == "--port" && i + 1 < arguments.size())
        {
            const std::string_view text = arguments[++i];
            const char* const end = std::to_address(text.end());
            const auto [stopped, error] =
                std::from_chars(std::to_address(text.begin()), end, options.port);
            if (error != std::errc{} || stopped != end || options.port == 0)
            {
                return std::unexpected("--port needs a number from 1 to 65535");
            }
        }
        else
        {
            return std::unexpected("unknown or incomplete option '" + std::string(name) + "'");
        }
    }
    if (options.demo && options.bluetooth)
    {
        return std::unexpected("--demo cannot be combined with --bluetooth or --device");
    }
    if (options.mode == InputMode::Native && !options.bluetooth)
    {
        return std::unexpected("--native-input needs --bluetooth or --device");
    }
    return options;
}

} // namespace switch2::emulation
