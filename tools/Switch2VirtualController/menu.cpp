#include "menu.h"

#include "battery_warning.h"
#include "console.h"
#include "controller_input.h"
#include "controller_list.h"
#include "controller_session.h"
#include "network.h"
#include "notification.h"
#include "saved_controllers.h"
#include "saved_volume.h"
#include "session_status.h"
#include "usbip_client.h"
#include "wanted_controllers.h"

#include "switch2/audio/volume.h"
#include "switch2/bluetooth/scanner.h"
#include "switch2/bluetooth/types.h"

#include <windows.h>

#include <winrt/base.h>

#include <conio.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <expected>
#include <format>
#include <memory>
#include <mutex>
#include <optional>
#include <print>
#include <span>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace switch2::emulation
{
namespace
{

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

// Shared between the scanning thread, Windows' callbacks, the sessions and the menu.
struct Shared
{
    explicit Shared(std::span<const SavedController> saved) : list(saved) {}

    WantedControllers wanted; // Has its own lock.
    std::mutex mutex;         // For the rest.
    ControllerList list;
    std::uint64_t ownAddress{};
    std::string problem;
};

void SetProblem(Shared& shared, std::string problem)
{
    const std::scoped_lock lock(shared.mutex);
    shared.problem = std::move(problem);
}

void UpdateOwnAddress(Shared& shared)
{
    const std::uint64_t address = bluetooth::AdapterAddress().value_or(0);
    shared.wanted.SetOwnAddress(address);
    const std::scoped_lock lock(shared.mutex);
    shared.ownAddress = address;
}

// Repeats short scans while one is needed, so that turning Bluetooth on or changing the adapter is
// noticed.
void ScanRepeatedly(const std::stop_token& stopToken, const std::shared_ptr<Shared>& shared)
{
    winrt::init_apartment();
    while (!stopToken.stop_requested())
    {
        if (!shared->wanted.NeedsScan(Clock::now()))
        {
            std::this_thread::sleep_for(50ms);
            continue;
        }
        UpdateOwnAddress(*shared);
        const auto found = bluetooth::ScanForControllers(
            {.duration = 30s,
             .onAdvertisement =
                 [shared](const bluetooth::DiscoveredController& controller) {
                     {
                         const std::scoped_lock lock(shared->mutex);
                         shared->list.Add(controller, Clock::now());
                         shared->problem.clear();
                     }
                     return shared->wanted.Report(controller);
                 },
             .isNeeded = [shared] { return shared->wanted.NeedsScan(Clock::now()); }},
            stopToken);
        SetProblem(*shared, found ? std::string() : tools::Describe(found.error()));
        const auto retry = Clock::now() + (found ? 0s : 2s);
        while (!stopToken.stop_requested() && Clock::now() < retry)
        {
            std::this_thread::sleep_for(50ms);
        }
    }
}

// An exception must not leave the thread, because that would end the program.
void Scan(const std::stop_token& stopToken, const std::shared_ptr<Shared>& shared)
{
    try
    {
        ScanRepeatedly(stopToken, shared);
    }
    catch (const winrt::hresult_error& error)
    {
        SetProblem(*shared, "Bluetooth stopped, so restart this program: " +
                                winrt::to_string(error.message()));
    }
    catch (const std::exception& error)
    {
        SetProblem(*shared,
                   std::string("Bluetooth stopped, so restart this program: ") + error.what());
    }
}

ControllerSource SharedScan(const std::shared_ptr<Shared>& shared, std::uint64_t address)
{
    return {.find = [shared, address](const std::stop_token& stopToken, const auto& /*device*/)
                -> std::expected<std::optional<bluetooth::DiscoveredController>, std::string> {
                while (!stopToken.stop_requested())
                {
                    if (auto found = shared->wanted.Find(address); found)
                    {
                        return found;
                    }
                    std::this_thread::sleep_for(50ms);
                }
                shared->wanted.Release(address);
                return std::nullopt;
            },
            .connected = [shared, address] { shared->wanted.SetConnected(address); },
            .ended = [shared, address] { shared->wanted.Release(address); }};
}

// Lets the menu redraw the page in place, and puts the window back as it was.
class MenuScreen
{
  public:
    // Check IsReady: the output or the keyboard may not be a console window.
    MenuScreen()
    {
        DWORD inputMode = 0;
        if (GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &inputMode) != FALSE &&
            GetConsoleMode(output_, &oldMode_) != FALSE)
        {
            ready_ =
                SetConsoleMode(output_, oldMode_ | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != FALSE;
        }
        if (ready_)
        {
            std::print("\x1b[?25l\x1b[2J"); // Hide the cursor, clear the window.
        }
    }
    ~MenuScreen()
    {
        if (ready_)
        {
            static_cast<void>(std::fputs("\x1b[0m\x1b[?25h", stdout));
            SetConsoleMode(output_, oldMode_);
        }
    }
    MenuScreen(const MenuScreen&) = delete;
    MenuScreen& operator=(const MenuScreen&) = delete;
    MenuScreen(MenuScreen&&) = delete;
    MenuScreen& operator=(MenuScreen&&) = delete;

    [[nodiscard]] bool IsReady() const
    {
        return ready_;
    }

    // Overwrites the old text instead of clearing the window first, which would flicker.
    void Show(const std::string& text)
    {
        if (text == shown_)
        {
            return;
        }
        std::string output = "\x1b[H";
        for (const char character : text)
        {
            output += character == '\n' ? "\x1b[K\n" : std::string(1, character);
        }
        std::print("{}\x1b[J", output);
        shown_ = text;
    }

  private:
    HANDLE output_{GetStdHandle(STD_OUTPUT_HANDLE)};
    DWORD oldMode_{};
    bool ready_{};
    std::string shown_;
};

// Nothing for arrow and function keys, which arrive as two codes. The second one can look like a
// letter.
std::optional<int> ReadKey()
{
    const int key = _getch();
    if (key == 0 || key == 0xE0)
    {
        static_cast<void>(_getch());
        return std::nullopt;
    }
    return key;
}

class Menu
{
  public:
    Menu(std::shared_ptr<Shared> shared, std::string message)
        : shared_(std::move(shared)), message_(std::move(message))
    {
    }

    // False if the user wants to quit.
    [[nodiscard]] bool HandleKey(int key);
    // Notices what the sessions did.
    void Update();
    [[nodiscard]] std::string Format() const;
    // Starts disconnecting them all. The destructor waits for that.
    void StopAll();

  private:
    void UseNumber(unsigned number, ControllerList::NextKey purpose);
    void Toggle(unsigned number);
    void Delete(unsigned number);
    void ToggleSound(unsigned number);
    void ChangeVolume(int key);
    void Store();
    void WarnAboutBattery(unsigned number, const SessionView& view);
    [[nodiscard]] std::unique_ptr<ControllerSession>& SessionOf(unsigned number)
    {
        return sessions_.at(number - 1);
    }

    std::shared_ptr<Shared> shared_;
    std::string message_;
    ControllerList::NextKey nextKey_{ControllerList::NextKey::Toggles};
    unsigned details_{}; // The controller to show information about, or zero.
    unsigned volume_{LoadVolume(audio::kMaximumVolume, audio::kDefaultVolume)};
    std::array<std::unique_ptr<ControllerSession>, kMaximumControllers> sessions_;
    std::array<BatteryWarning, kMaximumControllers> batteryWarnings_;
    Notifier notifier_;
};

bool Menu::HandleKey(int key)
{
    using enum ControllerList::NextKey;
    message_.clear();
    const auto purpose = std::exchange(nextKey_, Toggles);
    if (purpose == ShowsInformation)
    {
        details_ = 0;
    }
    if (key >= '1' && key <= '9')
    {
        UseNumber(static_cast<unsigned>(key - '0'), purpose);
        return true;
    }
    constexpr int kCtrlC = 3; // Read as a key if it is pressed at the wrong moment.
    if (key == kCtrlC)
    {
        return false;
    }
    if (purpose != Toggles)
    {
        return true; // Any other key only cancels.
    }
    if (key == 'd' || key == 'D')
    {
        nextKey_ = Deletes;
    }
    else if (key == 'i' || key == 'I')
    {
        nextKey_ = ShowsInformation;
    }
    else if (key == 'h' || key == 'H')
    {
        nextKey_ = TogglesSound;
    }
    else if (key == '+' || key == '=' || key == '-') // Often + needs Shift, and = is that key.
    {
        ChangeVolume(key);
    }
    else if (key == 's' || key == 'S')
    {
        shared_->wanted.ToggleSearch(Clock::now());
    }
    return key != 'q' && key != 'Q';
}

void Menu::UseNumber(unsigned number, ControllerList::NextKey purpose)
{
    switch (purpose)
    {
    case ControllerList::NextKey::Toggles:
        Toggle(number);
        break;
    case ControllerList::NextKey::Deletes:
        Delete(number);
        break;
    case ControllerList::NextKey::ShowsInformation:
        details_ = number;
        break;
    case ControllerList::NextKey::TogglesSound:
        ToggleSound(number);
        break;
    }
}

void Menu::ToggleSound(unsigned number)
{
    if (const auto& session = SessionOf(number);
        session && session->View().state == SessionState::Connected)
    {
        session->ToggleSound();
        return;
    }
    message_ = std::format("Controller {} is not connected", number);
}

void Menu::ChangeVolume(int key)
{
    const unsigned old = volume_;
    if (key == '-')
    {
        volume_ -= volume_ > 0 ? 1U : 0U;
    }
    else
    {
        volume_ = std::min(volume_ + 1, audio::kMaximumVolume);
    }
    if (volume_ == old)
    {
        return;
    }
    // Also shown while no sound is on, because it counts for the next time.
    message_ = std::format("Headphone volume set to {} of {}", volume_, audio::kMaximumVolume);
    if (const auto stored = SaveVolume(volume_); !stored)
    {
        message_ = stored.error();
    }
    for (const auto& session : sessions_)
    {
        if (session)
        {
            session->SetVolume(volume_);
        }
    }
}

void Menu::Toggle(unsigned number)
{
    auto& session = SessionOf(number);
    if (session)
    {
        session->Stop();
        return;
    }
    const std::scoped_lock lock(shared_->mutex);
    const auto address = shared_->list.AddressOf(number);
    if (!address)
    {
        return;
    }
    auto started = ControllerSession::Start(number, *address, SharedScan(shared_, *address));
    if (!started)
    {
        message_ = std::format("Controller {}: {}", number, started.error());
        return;
    }
    session = std::move(*started);
    session->SetVolume(volume_);
    // At once, so that the list cannot give its number to another controller.
    shared_->list.SetSession(number, session->View());
}

void Menu::Delete(unsigned number)
{
    if (const auto& session = SessionOf(number); session)
    {
        session->Stop();
    }
    bool changed = false;
    {
        const std::scoped_lock lock(shared_->mutex);
        changed = shared_->list.Delete(number);
    }
    if (changed)
    {
        message_ = std::format("Controller {} deleted", number);
        Store();
    }
}

void Menu::Store()
{
    const auto saved = [this] {
        const std::scoped_lock lock(shared_->mutex);
        return shared_->list.Saved();
    }();
    if (const auto stored = SaveControllers(saved); !stored)
    {
        message_ = stored.error();
    }
}

void Menu::WarnAboutBattery(unsigned number, const SessionView& view)
{
    if (view.state == SessionState::Connected && view.power &&
        batteryWarnings_.at(number - 1).Update(view.power))
    {
        // If Windows refuses, the page still shows the warning.
        static_cast<void>(notifier_.Show(
            std::format("Controller {} battery: {}%", number, BatteryPercent(*view.power)),
            "Charge it soon."));
    }
}

void Menu::Update()
{
    bool changed = false;
    for (unsigned number = 1; number <= sessions_.size(); ++number)
    {
        auto& session = SessionOf(number);
        if (!session)
        {
            continue;
        }
        const bool finished = session->IsFinished();
        const auto view = session->View();
        if (!finished)
        {
            WarnAboutBattery(number, view);
        }
        const std::scoped_lock lock(shared_->mutex);
        if (finished)
        {
            if (!view.problem.empty())
            {
                message_ = std::format("Controller {}: {}", number, view.problem);
            }
            shared_->list.SetSession(number, std::nullopt);
            session.reset();
            batteryWarnings_.at(number - 1) = {}; // The next one may be another controller.
            continue;
        }
        shared_->list.SetSession(number, view);
        if (view.state == SessionState::Connected && shared_->list.Save(number))
        {
            changed = true;
        }
    }
    if (changed)
    {
        Store();
    }
}

std::string Menu::Format() const
{
    const auto now = Clock::now();
    const auto search = shared_->wanted.Search(now);
    const std::scoped_lock lock(shared_->mutex);
    return shared_->list.Format({.ownAddress = shared_->ownAddress,
                                 .problem = shared_->problem,
                                 .message = message_,
                                 .nextKey = nextKey_,
                                 .details = details_,
                                 .search = search,
                                 .volume = volume_,
                                 .maximumVolume = audio::kMaximumVolume},
                                now);
}

void Menu::StopAll()
{
    for (const auto& session : sessions_)
    {
        if (session)
        {
            session->Stop();
        }
    }
}

} // namespace

std::expected<void, std::string> RunMenu()
{
    if (const auto client = FindUsbipClient(); !client)
    {
        return std::unexpected(client.error());
    }
    const Winsock winsock;
    if (!winsock.IsReady())
    {
        return std::unexpected("Windows networking is unavailable");
    }
    const auto saved = LoadControllers();
    MenuScreen screen;
    if (!screen.IsReady())
    {
        return std::unexpected("the menu needs a console window; see --help for the options");
    }
    const auto shared = std::make_shared<Shared>(saved.value_or(std::vector<SavedController>{}));
    const std::jthread scanner(
        [shared](const std::stop_token& stopToken) { Scan(stopToken, shared); });
    Menu menu(shared, saved.error_or(""));
    while (!tools::StopRequested())
    {
        menu.Update();
        screen.Show(menu.Format());
        if (_kbhit() == 0)
        {
            std::this_thread::sleep_for(50ms);
            continue;
        }
        if (const auto key = ReadKey(); key && !menu.HandleKey(*key))
        {
            break;
        }
    }
    menu.StopAll();
    screen.Show("Disconnecting...\n");
    return {};
}

} // namespace switch2::emulation
