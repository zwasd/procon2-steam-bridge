#include "server_options.h"

#include "demo_input.h"

#include "switch2/common/selection.h"
#include "switch2/sessions/controller_link.h"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

namespace switch2::cli
{
namespace
{

std::optional<std::uint16_t> ParsePort(std::string_view text)
{
    std::uint16_t port = 0;
    const char* const end = std::to_address(text.end());
    const auto [stopped, error] = std::from_chars(std::to_address(text.begin()), end, port);
    if (error != std::errc{} || stopped != end || port == 0)
    {
        return std::nullopt;
    }
    return port;
}

std::expected<Options, std::string> CheckCombination(const Options& options)
{
    if (options.session.demo && options.session.bluetooth)
    {
        return std::unexpected("--demo cannot be combined with --bluetooth or --device");
    }
    if (options.session.mode == sessions::InputMode::Native && !options.session.bluetooth)
    {
        return std::unexpected("--native-input needs --bluetooth or --device");
    }
    if (options.sound &&
        (!options.session.bluetooth || options.session.mode == sessions::InputMode::Native))
    {
        return std::unexpected(
            "--sound needs --bluetooth or --device, and does not work with --native-input");
    }
    return options;
}

} // namespace

std::expected<Options, std::string> ParseOptions(std::span<const std::string_view> arguments)
{
    Options options;
    for (std::size_t i = 0; i < arguments.size(); ++i)
    {
        const std::string_view name = arguments[i];
        if (name == "--demo")
        {
            options.session.demo = DemoState;
        }
        else if (name == "--bluetooth")
        {
            options.session.bluetooth = true;
        }
        else if (name == "--attach")
        {
            options.session.attach = true;
        }
        else if (name == "--sound")
        {
            options.sound = true;
        }
        else if (name == "--native-input")
        {
            options.session.mode = sessions::InputMode::Native;
        }
        else if (name == "--device" && i + 1 < arguments.size())
        {
            const auto device = common::ParseDeviceSelector(arguments[++i]);
            if (!device || device->lastByteOnly)
            {
                return std::unexpected(
                    "--device needs the full address, which Switch2Tray shows under Settings");
            }
            options.device = *device;
            options.session.bluetooth = true;
        }
        else if (name == "--help" || name == "-h" || name == "help")
        {
            options.help = true;
        }
        else if (name == "--port" && i + 1 < arguments.size())
        {
            const auto port = ParsePort(arguments[++i]);
            if (!port)
            {
                return std::unexpected("--port needs a number from 1 to 65535");
            }
            options.session.port = *port;
        }
        else
        {
            return std::unexpected("unknown or incomplete option '" + std::string(name) + "'");
        }
    }
    return CheckCombination(options);
}

} // namespace switch2::cli
