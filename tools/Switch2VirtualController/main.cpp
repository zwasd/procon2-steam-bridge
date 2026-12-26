#include "attach_schedule.h"
#include "console.h"
#include "controller_input.h"
#include "controller_link.h"
#include "menu.h"
#include "network.h"
#include "selection.h"
#include "server.h"
#include "server_options.h"
#include "session_input.h"
#include "usbip_client.h"

#include "switch2/emulation/usbip_session.h"

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <expected>
#include <memory>
#include <optional>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace switch2::emulation
{
namespace
{

using namespace std::chrono_literals;
using tools::HandleCtrlC;
using tools::StopRequested;
using tools::StopSource;

// Ends the Bluetooth thread even if an exception ends the server.
class StopOnExit
{
  public:
    StopOnExit() = default;
    ~StopOnExit()
    {
        StopSource().request_stop();
    }
    StopOnExit(const StopOnExit&) = delete;
    StopOnExit& operator=(const StopOnExit&) = delete;
    StopOnExit(StopOnExit&&) = delete;
    StopOnExit& operator=(StopOnExit&&) = delete;
};

// Serves one client after another until the user stops the program.
std::expected<void, std::string> ServeClients(const Socket& listener, const Options& options,
                                              ControllerLink& link)
{
    std::optional<AttachProcess> attaching;
    AttachSchedule schedule;
    while (!StopRequested())
    {
        const auto now = std::chrono::steady_clock::now();
        schedule.Update(IsControllerConnected(options, link, now), now);
        // The host reads the controller's data as soon as it attaches, so have it ready.
        const bool lacksData =
            options.bluetooth && options.mode == InputMode::Native && !link.data.load();
        if (lacksData || (options.attach && schedule.IsGone()))
        {
            std::this_thread::sleep_for(100ms);
            continue;
        }
        if (options.attach && schedule.TakeAttach())
        {
            auto started = AttachProcess::Start(options.port, kBusId);
            if (!started)
            {
                return std::unexpected(started.error());
            }
            attaching.emplace(std::move(*started));
        }
        if (attaching && attaching->HasFailed())
        {
            std::println("Warning: usbip-win2 could not attach the controller.");
        }
        if (!listener.WaitForInput(200ms))
        {
            continue;
        }
        const Socket client(accept(listener.Get(), nullptr, nullptr));
        if (client.IsValid())
        {
            Serve(client, options, link, schedule);
            if (options.attach && schedule.IsGone())
            {
                std::println("Removed from Windows until the controller is back.");
            }
        }
    }
    return {};
}

std::expected<void, std::string> Run(const Options& options)
{
    if (options.attach)
    {
        if (const auto client = FindUsbipClient(); !client)
        {
            return std::unexpected(client.error());
        }
    }
    const Winsock winsock;
    if (!winsock.IsReady())
    {
        return std::unexpected("Windows networking is unavailable");
    }
    const auto listener = Listen(options.port);
    if (!listener)
    {
        return std::unexpected(listener.error());
    }
    std::println("Listening on 127.0.0.1:{}, device {}. Press Ctrl+C to stop.", options.port,
                 kBusId);
    const auto link = std::make_shared<ControllerLink>();
    std::expected<void, std::string> bluetoothResult; // Read only after the thread has ended.
    std::jthread bluetoothThread;
    if (options.bluetooth)
    {
        bluetoothThread = std::jthread([&options, &bluetoothResult, link] {
            bluetoothResult =
                RunControllerInput(StopSource().get_token(), options.device, options.mode, link);
            // Without a controller there is nothing to serve, so do not carry on.
            StopSource().request_stop();
        });
    }
    const StopOnExit stopOnExit; // Destroyed before the thread, which waits for this.
    if (const auto served = ServeClients(*listener, options, *link); !served)
    {
        return served;
    }
    if (bluetoothThread.joinable())
    {
        bluetoothThread.join();
    }
    std::println("Stopped.");
    return bluetoothResult;
}

// Lets the user pick a controller, then shows it to Steam.
std::expected<void, std::string> RunMenu()
{
    if (const auto client = FindUsbipClient(); !client)
    {
        return std::unexpected(client.error());
    }
    const auto chosen = ChooseFromMenu();
    if (!chosen)
    {
        return std::unexpected(chosen.error());
    }
    if (!*chosen)
    {
        return {};
    }
    return Run({.bluetooth = true,
                .attach = true,
                .device = tools::DeviceSelector{.address = **chosen, .lastByteOnly = false},
                .showCommands = false});
}

int RunFromArguments(std::span<const std::string_view> arguments)
{
    const auto options = ParseOptions(arguments);
    if (!options)
    {
        std::println(stderr, "Error: {}\n\n{}", options.error(), kUsage);
        return 2;
    }
    if (options->help)
    {
        std::print("{}", kUsage);
        return 0;
    }
    HandleCtrlC();
    if (const auto result = arguments.empty() ? RunMenu() : Run(*options); !result)
    {
        std::println(stderr, "Error: {}", result.error());
        return 1;
    }
    return 0;
}

} // namespace
} // namespace switch2::emulation

int main(int argc, char* argv[])
{
    // Otherwise a log file stays empty until the program ends. Without this it still works.
    static_cast<void>(std::setvbuf(stdout, nullptr, _IONBF, 0));
    return switch2::tools::RunMain(std::span(argv, static_cast<std::size_t>(argc)),
                                   switch2::emulation::RunFromArguments);
}
