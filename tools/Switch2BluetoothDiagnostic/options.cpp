#include "options.h"

#include <charconv>
#include <format>
#include <system_error>

namespace switch2::diagnostic
{
namespace
{

using namespace std::chrono_literals;

constexpr unsigned kMaximumSeconds = 24 * 60 * 60;
constexpr unsigned kMaximumDevices = 99;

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
    if (text == "help" || text == "--help" || text == "-h")
    {
        return Command::Help;
    }
    return std::unexpected(std::format("unknown command '{}'", text));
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
        return ParseNumber(name, value, kMaximumDevices).transform([&options](unsigned device) {
            options.device = device;
        });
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
    if (name == "--report")
    {
        if (value != "05" && value != "09")
        {
            return std::unexpected("--report must be 05 or 09");
        }
        options.report = value == "09" ? bluetooth::InputReportKind::ProController
                                       : bluetooth::InputReportKind::Common;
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
        if (name == "--show-addresses")
        {
            options.showAddresses = true;
            continue;
        }
        if (rest.empty())
        {
            return std::unexpected(std::format("'{}' is unknown or needs a value", name));
        }
        if (const auto applied = ApplyOption(options, name, rest.front()); !applied)
        {
            return std::unexpected(applied.error());
        }
        rest = rest.subspan(1);
    }
    return options;
}

} // namespace switch2::diagnostic
