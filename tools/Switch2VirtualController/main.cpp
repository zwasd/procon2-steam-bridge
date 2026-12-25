#include "controller_input.h"

#include "usbip_client.h"

#include "switch2/emulation/stick_scaling.h"
#include "switch2/emulation/usbip_session.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <windows.h>

#include <timeapi.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <expected>
#include <memory>
#include <numbers>
#include <optional>
#include <print>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace switch2::emulation
{
namespace
{

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

// Port 3240 is the usual one, but usbipd-win may already be using it.
constexpr std::uint16_t kDefaultPort = 3241;
// How often the published descriptors let the host ask for input.
constexpr auto kReportInterval = 4ms;
constexpr DWORD kSendTimeoutMilliseconds = 5000;
// A client that connects but never attaches would keep others out.
constexpr auto kAttachTimeout = 2s;
constexpr SOCKET kNoSocket = INVALID_SOCKET;

constexpr std::string_view kUsage =
    R"(Switch2VirtualController: a virtual Switch 2 Pro Controller for USB/IP clients

Accepts connections from this PC only. It installs nothing. A separate USB/IP
client, such as usbip-win2, must attach the controller to Windows.

Options:
  --port N   Port to listen on (default 3241)
  --bluetooth
             Use the buttons, sticks, motion and rumble of a real Pro Controller 2,
             once it is in pairing mode, or once you press a button if it is paired
             with this PC. Only that one is accepted until a restart.
             The host sees a made-up serial number and calibration.
             Steam may turn these into mouse clicks and key presses.
  --device 5A
             The same, but only for the controller whose address ends like this.
             A full address is safer if other controllers are nearby.
  --attach   Attach the controller with usbip-win2, which must already be installed.
             With --bluetooth, this waits until the controller is connected.
  --native-input
             With --bluetooth, forward the controller's own reports, serial number and
             calibration. For testing only: Steam cannot read most of the motion data,
             which the controller sends in another form over Bluetooth.
  --demo     Press each button in turn and move the sticks. Steam may turn these
             into mouse clicks and key presses, so close other programs first.

Press Ctrl+C to stop.
)";

struct Options
{
    std::uint16_t port{kDefaultPort};
    bool demo{};
    bool bluetooth{};
    bool attach{};
    InputMode mode{InputMode::Rebuilt};
    std::optional<diagnostic::DeviceSelector> device;
    bool help{};
};

std::stop_source& StopSource()
{
    static std::stop_source source;
    return source;
}

bool StopRequested()
{
    return StopSource().stop_requested();
}

BOOL WINAPI HandleConsoleEvent(DWORD event)
{
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT)
    {
        return FALSE;
    }
    // A second press lets Windows end the program.
    return StopSource().request_stop() ? TRUE : FALSE;
}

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
            const auto device = diagnostic::ParseDeviceSelector(arguments[++i]);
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

std::string LastSocketError(std::string_view action)
{
    return std::string(action) + ": " + std::system_category().message(WSAGetLastError());
}

// Winsock takes most data as untyped characters.
const char* AsChars(const void* data)
{
    return static_cast<const char*>(data);
}

const sockaddr* AsSocketAddress(const void* address)
{
    return static_cast<const sockaddr*>(address);
}

class Socket
{
  public:
    explicit Socket(SOCKET handle) : handle_(handle) {}
    ~Socket()
    {
        if (IsValid())
        {
            closesocket(handle_);
        }
    }
    Socket(Socket&& other) noexcept : handle_(std::exchange(other.handle_, kNoSocket)) {}
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    Socket& operator=(Socket&&) = delete;

    [[nodiscard]] bool IsValid() const
    {
        return handle_ != kNoSocket;
    }
    [[nodiscard]] SOCKET Get() const
    {
        return handle_;
    }

    // True if there is something to read, or the other side has gone.
    [[nodiscard]] bool WaitForInput(std::chrono::milliseconds timeout) const
    {
        WSAPOLLFD entry{.fd = handle_, .events = POLLRDNORM, .revents = 0};
        return WSAPoll(&entry, 1, static_cast<INT>(timeout.count())) != 0;
    }

    [[nodiscard]] bool SendAll(std::span<const std::byte> data) const
    {
        while (!data.empty())
        {
            const int sent = send(handle_, AsChars(data.data()), static_cast<int>(data.size()), 0);
            if (sent <= 0)
            {
                return false;
            }
            data = data.subspan(static_cast<std::size_t>(sent));
        }
        return true;
    }

  private:
    SOCKET handle_;
};

class Winsock
{
  public:
    Winsock() : error_(WSAStartup(MAKEWORD(2, 2), &data_)) {}
    ~Winsock()
    {
        if (IsReady())
        {
            WSACleanup();
        }
    }
    Winsock(const Winsock&) = delete;
    Winsock& operator=(const Winsock&) = delete;
    Winsock(Winsock&&) = delete;
    Winsock& operator=(Winsock&&) = delete;

    [[nodiscard]] bool IsReady() const
    {
        return error_ == 0;
    }

  private:
    WSADATA data_{};
    int error_;
};

// Windows normally wakes a waiting program only about every 16 ms.
class FineTimer
{
  public:
    FineTimer() : active_(timeBeginPeriod(1) == TIMERR_NOERROR) {}
    ~FineTimer()
    {
        if (active_)
        {
            timeEndPeriod(1);
        }
    }
    FineTimer(const FineTimer&) = delete;
    FineTimer& operator=(const FineTimer&) = delete;
    FineTimer(FineTimer&&) = delete;
    FineTimer& operator=(FineTimer&&) = delete;

  private:
    bool active_;
};

std::expected<Socket, std::string> Listen(std::uint16_t port)
{
    Socket listener(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (!listener.IsValid())
    {
        return std::unexpected(LastSocketError("creating a socket"));
    }
    // Stops another program from quietly sharing the port.
    const BOOL exclusive = TRUE;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // Never reachable from the network.
    if (setsockopt(listener.Get(), SOL_SOCKET, SO_EXCLUSIVEADDRUSE, AsChars(&exclusive),
                   sizeof(exclusive)) != 0 ||
        bind(listener.Get(), AsSocketAddress(&address), sizeof(address)) != 0 ||
        listen(listener.Get(), 1) != 0)
    {
        return std::unexpected(LastSocketError("listening on port " + std::to_string(port)));
    }
    return listener;
}

core::ControllerState DemoState(Clock::duration elapsed)
{
    using enum protocol::Button;
    static constexpr std::array kButtons{A,       B, X,  Y,  Up,        Down,      Left,
                                         Right,   L, R,  Zl, Zr,        Minus,     Plus,
                                         Capture, C, Gl, Gr, LeftStick, RightStick};
    // Home is left out, because it opens Steam's own menus.
    const auto milliseconds =
        std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
    const auto step = static_cast<std::size_t>(milliseconds / 500);
    const bool pressed = milliseconds % 500 < 250;
    const double angle = static_cast<double>(milliseconds % 4000) / 4000.0 * 2.0 * std::numbers::pi;
    const auto position = [](double value) {
        return static_cast<std::uint16_t>(kStickCentre + std::lround(1400.0 * value));
    };

    protocol::CommonInputReport state;
    state.timestampMilliseconds = static_cast<std::uint32_t>(milliseconds);
    state.buttons = pressed ? std::to_underlying(kButtons.at(step % kButtons.size())) : 0U;
    state.leftStick = {.x = position(std::cos(angle)), .y = position(std::sin(angle))};
    state.rightStick = {.x = position(std::sin(angle)), .y = position(std::cos(angle))};
    state.batteryMillivolts = 4000;
    return {.input = state, .motion = {}};
}

// Chooses the next input report. False if the host should wait, because there is nothing new.
bool PrepareReport(VirtualController& controller, const Options& options, ControllerLink& link,
                   Clock::duration elapsed)
{
    if (options.demo)
    {
        controller.SetState(DemoState(elapsed));
        return true;
    }
    if (!options.bluetooth)
    {
        return true;
    }
    const auto now = Clock::now();
    if (options.mode == InputMode::Rebuilt)
    {
        if (const auto state = link.input.Get(now); state)
        {
            controller.SetState(*state);
        }
        else
        {
            controller.SetResting();
        }
        return true;
    }
    if (auto report = link.reports.Take(); report)
    {
        controller.Forward(std::move(*report));
        return true;
    }
    controller.SetResting();
    return link.reports.IsSilent(now);
}

// Hands on what the host asked for.
void CopyRequests(VirtualController& controller, ControllerLink& link)
{
    if (const auto wanted = controller.TakeRumble(); wanted)
    {
        link.rumble.Set(*wanted, Clock::now());
    }
    link.selectedReport = controller.SelectedReport();
    if (const auto lights = controller.PlayerLights(); lights)
    {
        link.playerLights = *lights;
    }
}

void Serve(const Socket& client, const Options& options, ControllerLink& link)
{
    const DWORD sendTimeout = kSendTimeoutMilliseconds;
    const BOOL noDelay = TRUE;
    setsockopt(client.Get(), SOL_SOCKET, SO_SNDTIMEO, AsChars(&sendTimeout), sizeof(sendTimeout));
    setsockopt(client.Get(), IPPROTO_TCP, TCP_NODELAY, AsChars(&noDelay), sizeof(noDelay));

    const FineTimer fineTimer;
    UsbipSession session;
    if (const auto data = link.data.load(); data)
    {
        session.Controller().UseControllerData(data);
    }
    bool announced = false;
    const auto start = Clock::now();
    auto nextReport = start;
    std::array<char, 4096> buffer{};
    while (!StopRequested() && !session.IsFinished())
    {
        const auto wait = std::chrono::ceil<std::chrono::milliseconds>(nextReport - Clock::now());
        if (client.WaitForInput(std::clamp<std::chrono::milliseconds>(wait, 0ms, kReportInterval)))
        {
            const int received =
                recv(client.Get(), buffer.data(), static_cast<int>(buffer.size()), 0);
            if (received <= 0)
            {
                break;
            }
            const auto data =
                std::as_bytes(std::span(buffer)).first(static_cast<std::size_t>(received));
            if (!client.SendAll(session.Receive(data)))
            {
                break;
            }
        }
        CopyRequests(session.Controller(), link);
        if (!session.IsAttached() && Clock::now() - start > kAttachTimeout)
        {
            break;
        }
        if (Clock::now() >= nextReport)
        {
            if (PrepareReport(session.Controller(), options, link, Clock::now() - start) &&
                !client.SendAll(session.Tick()))
            {
                break;
            }
            // After a delay, carry on from now instead of sending a burst.
            nextReport = std::max(nextReport + kReportInterval, Clock::now());
        }
        if (!announced && session.IsAttached())
        {
            announced = true;
            std::println("Attached.");
        }
        for (const auto& message : session.Controller().TakeMessages())
        {
            std::println("  {}", message);
        }
    }
    link.rumble.Clear();
    if (announced)
    {
        std::println("Detached.");
    }
}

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
    if (SetConsoleCtrlHandler(HandleConsoleEvent, TRUE) == FALSE)
    {
        std::println(stderr, "Warning: Ctrl+C will not stop cleanly.");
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
    std::optional<AttachProcess> attaching;
    bool attached = !options.attach;
    while (!StopRequested())
    {
        // The host reads the controller's data as soon as it attaches, so have it ready.
        if (options.bluetooth && options.mode == InputMode::Native && !link->data.load())
        {
            std::this_thread::sleep_for(100ms);
            continue;
        }
        if (!attached)
        {
            attached = true;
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
        if (!listener->WaitForInput(200ms))
        {
            continue;
        }
        const Socket client(accept(listener->Get(), nullptr, nullptr));
        if (client.IsValid())
        {
            Serve(client, options, *link);
        }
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
    if (options->help)
    {
        std::print("{}", kUsage);
        return 0;
    }
    if (const auto result = Run(*options); !result)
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
    try
    {
        const std::span programArguments(argv, static_cast<std::size_t>(argc));
        const std::vector<std::string_view> arguments(programArguments.begin() + 1,
                                                      programArguments.end());
        return switch2::emulation::RunFromArguments(arguments);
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
