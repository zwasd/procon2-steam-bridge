#include "options.h"
#include "report_statistics.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/bluetooth/scanner.h"

#include <windows.h>

#include <winrt/base.h>

#include <cstdio>
#include <exception>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <print>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace switch2::diagnostic
{
namespace
{

using namespace std::chrono_literals;
using bluetooth::BluetoothError;
using bluetooth::ControllerConnection;
using bluetooth::DiscoveredController;
using bluetooth::InputReport;

using Result = std::expected<void, std::string>;

std::stop_source& StopSource()
{
    static std::stop_source source;
    return source;
}

BOOL WINAPI HandleConsoleEvent(DWORD event)
{
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT)
    {
        return FALSE;
    }
    StopSource().request_stop();
    return TRUE;
}

std::string Describe(const BluetoothError& error)
{
    return std::format("{}: {}", bluetooth::ToString(error.code), error.detail);
}

void PrintController(std::size_t position, const DiscoveredController& controller,
                     const Options& options)
{
    const auto display = options.showAddresses ? bluetooth::AddressDisplay::Full
                                               : bluetooth::AddressDisplay::Redacted;
    std::println("  {}. {} [product {:04X}] {} {} dBm, {}", position,
                 protocol::ToString(controller.advertisement.model),
                 controller.advertisement.productId,
                 bluetooth::FormatAddress(controller.address, display),
                 controller.signalStrengthDbm, protocol::ToString(controller.advertisement.kind));
}

std::expected<std::vector<DiscoveredController>, std::string> FindControllers(
    std::chrono::seconds duration, const Options& options)
{
    std::println("Scanning for {}...", duration);
    auto found = bluetooth::ScanForControllers(duration, StopSource().get_token());
    if (!found)
    {
        return std::unexpected(Describe(found.error()));
    }
    std::println("Found {} controller(s).", found->size());
    for (std::size_t i = 0; i < found->size(); ++i)
    {
        PrintController(i + 1, (*found)[i], options);
    }
    return std::move(*found);
}

std::expected<ControllerConnection, std::string> ConnectToController(const Options& options)
{
    const auto found = FindControllers(10s, options);
    if (!found)
    {
        return std::unexpected(found.error());
    }
    if (StopSource().stop_requested())
    {
        return std::unexpected("stopped");
    }
    if (found->empty())
    {
        return std::unexpected(
            "no controller found; hold its sync button until the lights sweep, then try again");
    }
    if (found->size() > 1 && !options.device)
    {
        return std::unexpected("several controllers found; choose one with --device");
    }
    const std::size_t position = options.device.value_or(1);
    if (position > found->size())
    {
        return std::unexpected(std::format("there is no controller number {}", position));
    }

    std::println("Connecting...");
    auto connection = ControllerConnection::Open((*found)[position - 1]);
    if (!connection)
    {
        return std::unexpected(Describe(connection.error()));
    }
    if (connection->IsPairedInWindows())
    {
        std::println("Warning: this controller is paired in Windows Settings. Remove it there if "
                     "the connection is unreliable.");
    }
    return std::move(*connection);
}

void PrintLinkParameters(const ControllerConnection& connection)
{
    const auto link = connection.CurrentLinkParameters();
    if (!link)
    {
        std::println("Connection interval unavailable ({})", Describe(link.error()));
        return;
    }
    const std::chrono::duration<double, std::milli> interval = link->connectionInterval;
    std::println("Connection interval {:.2f} ms, latency {}", interval.count(),
                 link->peripheralLatency);
}

std::string JoinProperties(const std::vector<std::string>& properties)
{
    std::string result;
    for (const auto& property : properties)
    {
        if (!result.empty())
        {
            result += ", ";
        }
        result += property;
    }
    return result;
}

Result Scan(const Options& options)
{
    return FindControllers(options.duration, options).transform([](const auto& /*found*/) {});
}

Result Inspect(const Options& options)
{
    const auto connection = ConnectToController(options);
    if (!connection)
    {
        return std::unexpected(connection.error());
    }
    const auto services = connection->ListServices();
    if (!services)
    {
        return std::unexpected(Describe(services.error()));
    }
    PrintLinkParameters(*connection);

    bool complete = true;
    for (const auto& service : *services)
    {
        std::println("\nService {:#06x} {}", service.handle, service.uuid);
        if (service.error)
        {
            std::println("  could not be listed: {}", Describe(*service.error));
            complete = false;
        }
        for (const auto& characteristic : service.characteristics)
        {
            std::println("  Characteristic {:#06x} {} ({})", characteristic.handle,
                         characteristic.uuid, JoinProperties(characteristic.properties));
            for (const auto& descriptor : characteristic.descriptors)
            {
                std::println("    Descriptor {:#06x} {}", descriptor.handle, descriptor.uuid);
            }
        }
    }
    if (!complete)
    {
        std::println("\nThis listing is incomplete.");
    }
    return {};
}

// Hands reports from the Bluetooth thread to the thread that writes the file.
class ReportQueue
{
  public:
    void Push(InputReport report)
    {
        const std::scoped_lock lock(mutex_);
        if (reports_.size() >= kCapacity)
        {
            ++dropped_;
            return;
        }
        reports_.push_back(std::move(report));
    }

    [[nodiscard]] std::vector<InputReport> TakeAll()
    {
        const std::scoped_lock lock(mutex_);
        return std::exchange(reports_, {});
    }

    [[nodiscard]] std::size_t Dropped() const
    {
        const std::scoped_lock lock(mutex_);
        return dropped_;
    }

  private:
    static constexpr std::size_t kCapacity = 10'000;
    mutable std::mutex mutex_;
    std::vector<InputReport> reports_;
    std::size_t dropped_{};
};

void WriteReport(std::ofstream& file, const InputReport& report,
                 std::chrono::steady_clock::time_point start)
{
    const auto elapsed =
        std::chrono::duration_cast<std::chrono::microseconds>(report.receivedAt - start);
    std::string line = std::format("{},{},", elapsed.count(), report.data.size());
    for (const std::byte value : report.data)
    {
        std::format_to(std::back_inserter(line), "{:02x}", std::to_integer<unsigned>(value));
    }
    line += '\n';
    file << line;
}

std::expected<std::ofstream, std::string> CreateCaptureFile(const Options& options)
{
    auto path = options.output;
    if (path.empty())
    {
        const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
        path = std::format("{:%Y%m%d-%H%M%S}.capture.csv", now);
    }
    std::ofstream file(path, std::ios::out | std::ios::binary | std::ios::noreplace);
    if (!file)
    {
        return std::unexpected(
            std::format("could not create '{}'; it may already exist", path.string()));
    }
    file << std::format("# switch2-capture 1, report {:02x}\nelapsed_us,length,data\n",
                        std::to_underlying(options.report));
    std::println("Writing to {}", path.string());
    return file;
}

Result Capture(const Options& options)
{
    auto connection = ConnectToController(options);
    if (!connection)
    {
        return std::unexpected(connection.error());
    }
    auto file = CreateCaptureFile(options);
    if (!file)
    {
        return std::unexpected(file.error());
    }

    // Shared, because the callback may outlive this function by a moment.
    const auto queue = std::make_shared<ReportQueue>();
    const auto start = std::chrono::steady_clock::now();
    const auto started = connection->StartInput(
        options.report, [queue](InputReport report) { queue->Push(std::move(report)); });
    if (!started)
    {
        return std::unexpected(Describe(started.error()));
    }
    std::println("Capturing for {}. Press Ctrl+C to stop early.", options.duration);

    ReportStatistics statistics;
    const auto drain = [&] {
        for (const auto& report : queue->TakeAll())
        {
            statistics.Add(report.receivedAt);
            WriteReport(*file, report, start);
        }
    };
    while (!StopSource().stop_requested() && !connection->WasDisconnected() && *file &&
           std::chrono::steady_clock::now() - start < options.duration)
    {
        std::this_thread::sleep_for(50ms);
        drain();
    }
    const bool disconnected = connection->WasDisconnected();
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    if (!disconnected)
    {
        PrintLinkParameters(*connection);
    }
    connection->StopInput();
    drain();
    file->flush();

    const std::chrono::duration<double, std::milli> longest = statistics.LongestInterval();
    std::println("{} reports in {:.1f} s: {:.1f} per second, longest interval {:.1f} ms, "
                 "{} gap(s) of {} or more, {} dropped",
                 statistics.Count(), elapsed.count(), statistics.ReportsPerSecond(),
                 longest.count(), statistics.Gaps(), ReportStatistics::kGapThreshold,
                 queue->Dropped());
    if (!*file)
    {
        return std::unexpected("the capture file could not be written completely");
    }
    if (disconnected)
    {
        return std::unexpected("the controller disconnected");
    }
    if (statistics.Count() == 0)
    {
        return std::unexpected("connected, but no input reports arrived; the controller may need "
                               "a setup command first");
    }
    return {};
}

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

int Run(std::span<const std::string_view> arguments)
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
    if (SetConsoleCtrlHandler(HandleConsoleEvent, TRUE) == FALSE)
    {
        std::println(stderr, "Warning: Ctrl+C will not stop cleanly.");
    }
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
    try
    {
        const std::span programArguments(argv, static_cast<std::size_t>(argc));
        const std::vector<std::string_view> arguments(programArguments.begin() + 1,
                                                      programArguments.end());
        return switch2::diagnostic::Run(arguments);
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
