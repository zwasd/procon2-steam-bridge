#include "menu.h"

#include "console.h"
#include "controller_list.h"

#include "switch2/bluetooth/scanner.h"
#include "switch2/bluetooth/types.h"

#include <windows.h>

#include <winrt/base.h>

#include <conio.h>

#include <chrono>
#include <cstdint>
#include <exception>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <print>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>

namespace switch2::emulation
{
namespace
{

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

// Shared between the scanning thread, Windows' callbacks and the menu.
class SharedList
{
  public:
    void Add(const bluetooth::DiscoveredController& controller)
    {
        const std::scoped_lock lock(mutex_);
        list_.Add(controller, Clock::now());
    }
    void SetOwnAddress(std::uint64_t address)
    {
        const std::scoped_lock lock(mutex_);
        ownAddress_ = address;
    }
    void SetProblem(std::string problem)
    {
        const std::scoped_lock lock(mutex_);
        problem_ = std::move(problem);
    }
    [[nodiscard]] std::optional<std::uint64_t> Choose(char key) const
    {
        const std::scoped_lock lock(mutex_);
        return list_.Choose(key);
    }
    [[nodiscard]] std::string Format() const
    {
        const std::scoped_lock lock(mutex_);
        return list_.Format(ownAddress_, problem_, Clock::now());
    }

  private:
    mutable std::mutex mutex_;
    ControllerList list_;
    std::uint64_t ownAddress_{};
    std::string problem_;
};

// Repeats short scans, so that turning Bluetooth on or changing the adapter is noticed.
void ScanRepeatedly(const std::stop_token& stopToken, const std::shared_ptr<SharedList>& list)
{
    winrt::init_apartment();
    while (!stopToken.stop_requested())
    {
        list->SetOwnAddress(bluetooth::AdapterAddress().value_or(0));
        const auto found = bluetooth::ScanForControllers(
            {.duration = 30s,
             .onAdvertisement =
                 [list](const bluetooth::DiscoveredController& controller) {
                     list->Add(controller);
                     list->SetProblem({});
                     return false;
                 }},
            stopToken);
        list->SetProblem(found ? std::string() : tools::Describe(found.error()));
        const auto retry = Clock::now() + (found ? 0s : 2s);
        while (!stopToken.stop_requested() && Clock::now() < retry)
        {
            std::this_thread::sleep_for(50ms);
        }
    }
}

// An exception must not leave the thread, because that would end the program.
void Scan(const std::stop_token& stopToken, const std::shared_ptr<SharedList>& list)
{
    try
    {
        ScanRepeatedly(stopToken, list);
    }
    catch (const winrt::hresult_error& error)
    {
        list->SetProblem("Bluetooth stopped, so restart this program: " +
                         winrt::to_string(error.message()));
    }
    catch (const std::exception& error)
    {
        list->SetProblem(std::string("Bluetooth stopped, so restart this program: ") +
                         error.what());
    }
}

// False if the output or the keyboard is not a console window.
bool PrepareConsole()
{
    DWORD mode = 0;
    if (GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &mode) == FALSE)
    {
        return false;
    }
    const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    return GetConsoleMode(output, &mode) != FALSE &&
           SetConsoleMode(output, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != FALSE;
}

void ClearScreen()
{
    std::print("\x1b[2J\x1b[H");
}

} // namespace

std::expected<std::optional<std::uint64_t>, std::string> ChooseFromMenu()
{
    if (!PrepareConsole())
    {
        return std::unexpected("the menu needs a console window; see --help for the options");
    }
    const auto list = std::make_shared<SharedList>();
    // Stops and waits when this function returns, so that only one scan runs at a time.
    const std::jthread scanner([list](const std::stop_token& stopToken) { Scan(stopToken, list); });
    std::string shown;
    while (!tools::StopRequested())
    {
        if (auto text = list->Format(); text != shown)
        {
            ClearScreen();
            std::print("{}", text);
            shown = std::move(text);
        }
        if (_kbhit() == 0)
        {
            std::this_thread::sleep_for(50ms);
            continue;
        }
        const int key = _getch();
        constexpr int kCtrlC = 3; // Read as a key if it is pressed at the wrong moment.
        if (key == 'q' || key == 'Q' || key == kCtrlC)
        {
            break;
        }
        if (const auto address = list->Choose(static_cast<char>(key)); address)
        {
            ClearScreen();
            return address;
        }
    }
    return std::nullopt;
}

} // namespace switch2::emulation
