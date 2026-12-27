#include "server_options.h"

#include "switch2/audio/volume.h"
#include "switch2/common/console.h"
#include "switch2/emulation/usbip_session.h"
#include "switch2/sessions/controller_input.h"
#include "switch2/sessions/controller_link.h"
#include "switch2/sessions/network.h"
#include "switch2/sessions/saved_controllers.h"
#include "switch2/sessions/saved_volume.h"
#include "switch2/sessions/server.h"
#include "switch2/sessions/usbip_client.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <expected>
#include <memory>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace switch2::cli
{
namespace
{

using common::HandleCtrlC;
using common::StopSource;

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

unsigned VolumeFor(const Options& options)
{
    const auto saved =
        sessions::LoadControllers().value_or(std::vector<sessions::SavedController>{});
    const auto found =
        std::ranges::find_if(saved, [&options](const sessions::SavedController& controller) {
            return options.device && controller.address == options.device->address;
        });
    if (found != saved.end() && found->volume)
    {
        return *found->volume;
    }
    return sessions::LoadVolume(audio::kMaximumVolume, audio::kDefaultVolume);
}

std::expected<void, std::string> Run(const Options& options)
{
    if (options.session.attach)
    {
        if (const auto client = sessions::FindUsbipClient(); !client)
        {
            return std::unexpected(client.error());
        }
    }
    const sessions::Winsock winsock;
    if (!winsock.IsReady())
    {
        return std::unexpected("Windows networking is unavailable");
    }
    const auto listener = sessions::Listen(options.session.port);
    if (!listener)
    {
        return std::unexpected(listener.error());
    }
    std::println("Listening on 127.0.0.1:{}, device {}. Press Ctrl+C to stop.",
                 options.session.port, emulation::kBusId);
    const auto link = std::make_shared<sessions::ControllerLink>();
    link->status.PrintMessages();
    link->wantsSound = options.sound;
    link->volume = VolumeFor(options);
    std::expected<void, std::string> bluetoothResult; // Read only after the thread has ended.
    std::jthread bluetoothThread;
    if (const auto mode = options.session.ControllerMode(); mode)
    {
        bluetoothThread = std::jthread([&options, &bluetoothResult, link, mode = *mode] {
            bluetoothResult = sessions::RunControllerInput(StopSource().get_token(), options.device,
                                                           mode, link, sessions::OwnScan());
            // Without a controller there is nothing to serve, so do not carry on.
            StopSource().request_stop();
        });
    }
    const StopOnExit stopOnExit; // Destroyed before the thread, which waits for this.
    if (const auto served =
            sessions::ServeClients(*listener, options.session, *link, StopSource().get_token());
        !served)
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

int RunFromArguments(std::span<const std::string_view> arguments)
{
    const auto options = ParseOptions(arguments);
    if (!options)
    {
        std::println(stderr, "Error: {}\n\n{}", options.error(), kUsage);
        return 2;
    }
    if (options->help || arguments.empty())
    {
        std::print("{}", kUsage);
        return 0;
    }
    HandleCtrlC();
    if (const auto result = Run(*options); !result)
    {
        std::println(stderr, "Error: {}", result.error());
        return 1;
    }
    return 0;
}

} // namespace
} // namespace switch2::cli

int main(int argc, char* argv[])
{
    // Otherwise a log file stays empty until the program ends. Without this it still works.
    static_cast<void>(std::setvbuf(stdout, nullptr, _IONBF, 0));
    return switch2::common::RunMain(std::span(argv, static_cast<std::size_t>(argc)),
                                    switch2::cli::RunFromArguments);
}
