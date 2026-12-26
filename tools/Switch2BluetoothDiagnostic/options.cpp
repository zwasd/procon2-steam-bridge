#include "options.h"

#include "switch2/common/selection.h"
#include "switch2/protocol/input_report.h"

#include <charconv>
#include <chrono>
#include <expected>
#include <format>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

namespace switch2::diagnostic
{
namespace
{

using namespace std::chrono_literals;

constexpr unsigned kMaximumSeconds = 24 * 60 * 60;

std::expected<unsigned, std::string> ParseNumber(std::string_view name, std::string_view text,
                                                 unsigned maximum)
{
    unsigned value = 0;
    const char* const end = std::to_address(text.end());
    const auto [stopped, error] = std::from_chars(std::to_address(text.begin()), end, value);
    if (error != std::errc{} || stopped != end || value == 0 || value > maximum)
    {
        return std::unexpected(std::format("{} needs a whole number from 1 to {}", name, maximum));
    }
    return value;
}

std::expected<Command, std::string> ParseCommand(std::string_view text)
{
    if (text == "scan")
    {
        return Command::Scan;
    }
    if (text == "inspect")
    {
        return Command::Inspect;
    }
    if (text == "capture")
    {
        return Command::Capture;
    }
    if (text == "rumble")
    {
        return Command::Rumble;
    }
    if (text == "battery")
    {
        return Command::Battery;
    }
    if (text == "sound")
    {
        return Command::Sound;
    }
    if (text == "pair")
    {
        return Command::Pair;
    }
    if (text == "help" || text == "--help" || text == "-h")
    {
        return Command::Help;
    }
    return std::unexpected(std::format("unknown command '{}'", text));
}

bool AppliesTo(std::string_view name, Command command)
{
    if (name == "--seconds")
    {
        return command == Command::Scan || command == Command::Capture;
    }
    if (name == "--device")
    {
        return command != Command::Scan;
    }
    if (name == "--report" || name == "--output" || name == "--motion")
    {
        return command == Command::Capture;
    }
    if (name == "--replace-console")
    {
        return command == Command::Pair;
    }
    if (name == "--file" || name == "--send")
    {
        return command == Command::Sound;
    }
    return name == "--show-addresses";
}

std::expected<void, std::string> ApplyOption(Options& options, std::string_view name,
                                             std::string_view value)
{
    if (name == "--seconds")
    {
        return ParseNumber(name, value, kMaximumSeconds).transform([&options](unsigned seconds) {
            options.duration = std::chrono::seconds(seconds);
        });
    }
    if (name == "--device")
    {
        return common::ParseDeviceSelector(value).transform(
            [&options](const common::DeviceSelector& device) { options.device = device; });
    }
    if (name == "--output")
    {
        if (value.empty())
        {
            return std::unexpected("--output needs a file name");
        }
        options.output = value;
        return {};
    }
    if (name == "--file")
    {
        options.sound = value;
        return {};
    }
    if (name == "--report")
    {
        if (value != "05" && value != "09")
        {
            return std::unexpected("--report must be 05 or 09");
        }
        options.report = value == "09" ? protocol::InputReportKind::ProController
                                       : protocol::InputReportKind::Common;
        return {};
    }
    return std::unexpected(std::format("unknown option '{}'", name));
}

} // namespace

std::expected<Options, std::string> ParseOptions(std::span<const std::string_view> arguments)
{
    Options options;
    if (arguments.empty())
    {
        return options;
    }
    const auto command = ParseCommand(arguments.front());
    if (!command)
    {
        return std::unexpected(command.error());
    }
    options.command = *command;
    options.duration = options.command == Command::Capture ? 30s : 10s;

    for (auto rest = arguments.subspan(1); !rest.empty();)
    {
        const std::string_view name = rest.front();
        rest = rest.subspan(1);
        if (!AppliesTo(name, options.command))
        {
            return std::unexpected(
                std::format("option '{}' is unknown or does not apply to this command", name));
        }
        if (name == "--show-addresses")
        {
            options.showAddresses = true;
            continue;
        }
        if (name == "--replace-console")
        {
            options.replaceConsole = true;
            continue;
        }
        if (name == "--motion")
        {
            options.motion = true;
            continue;
        }
        if (name == "--send")
        {
            options.sendSound = true;
            continue;
        }
        if (rest.empty())
        {
            return std::unexpected(std::format("'{}' needs a value", name));
        }
        if (const auto applied = ApplyOption(options, name, rest.front()); !applied)
        {
            return std::unexpected(applied.error());
        }
        rest = rest.subspan(1);
    }
    if (options.command == Command::Sound && options.sound.empty())
    {
        return std::unexpected("sound needs --file");
    }
    return options;
}

} // namespace switch2::diagnostic
