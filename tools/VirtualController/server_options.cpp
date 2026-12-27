#include "server_options.h"

#include "demo_input.h"

#include "switch2/common/selection.h"
#include "switch2/sessions/controller_link.h"
#include "switch2/sessions/session_settings.h"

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

// The options that together choose the input.
struct InputOptions
{
    bool demo{};
    bool bluetooth{};
    bool native{};
};

std::expected<sessions::InputSource, std::string> ChooseInput(const InputOptions& input, bool sound)
{
    if (input.demo && input.bluetooth)
    {
        return std::unexpected("--demo cannot be combined with --bluetooth or --device");
    }
    if (input.native && !input.bluetooth)
    {
        return std::unexpected("--native-input needs --bluetooth or --device");
    }
    if (sound && (!input.bluetooth || input.native))
    {
        return std::unexpected(
            "--sound needs --bluetooth or --device, and does not work with --native-input");
    }
    if (input.demo)
    {
        return DemoState;
    }
    if (input.bluetooth)
    {
        return input.native ? sessions::InputMode::Native : sessions::InputMode::Rebuilt;
    }
    return sessions::NoInput{};
}

// False if it is not one of the options without a value.
bool ReadFlag(std::string_view name, Options& options, InputOptions& input)
{
    if (name == "--demo")
    {
        input.demo = true;
    }
    else if (name == "--bluetooth")
    {
        input.bluetooth = true;
    }
    else if (name == "--native-input")
    {
        input.native = true;
    }
    else if (name == "--attach")
    {
        options.session.attach = true;
    }
    else if (name == "--sound")
    {
        options.sound = true;
    }
    else if (name == "--help" || name == "-h" || name == "help")
    {
        options.help = true;
    }
    else
    {
        return false;
    }
    return true;
}

} // namespace

std::expected<Options, std::string> ParseOptions(std::span<const std::string_view> arguments)
{
    Options options;
    InputOptions input;
    for (std::size_t i = 0; i < arguments.size(); ++i)
    {
        const std::string_view name = arguments[i];
        if (ReadFlag(name, options, input))
        {
            continue;
        }
        if (name == "--device" && i + 1 < arguments.size())
        {
            const auto device = common::ParseDeviceSelector(arguments[++i]);
            if (!device || device->lastByteOnly)
            {
                return std::unexpected("--device needs the full address, which ProCon2SteamBridge "
                                       "shows under Settings");
            }
            options.device = *device;
            input.bluetooth = true;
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
    const auto source = ChooseInput(input, options.sound);
    if (!source)
    {
        return std::unexpected(source.error());
    }
    options.session.input = *source;
    return options;
}

} // namespace switch2::cli
