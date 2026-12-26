#include "menu.h"

#include "console.h"
#include "controller_list.h"
#include "controller_manager.h"
#include "notification.h"
#include "single_instance.h"

#include "switch2/audio/volume.h"

#include <windows.h>

#include <conio.h>

#include <chrono>
#include <cstdio>
#include <expected>
#include <format>
#include <memory>
#include <optional>
#include <print>
#include <string>
#include <thread>
#include <utility>

namespace switch2::emulation
{
namespace
{

using namespace std::chrono_literals;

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

// These are not characters. Their own codes, 72 and 80, are also those of H and P.
constexpr int kUpKey = 0x100 + 72;
constexpr int kDownKey = 0x100 + 80;
constexpr int kEnterKey = '\r';

// Nothing for function keys and the other arrows. They arrive as two codes, and the second one can
// look like a letter.
std::optional<int> ReadKey()
{
    const int key = _getch();
    if (key == 0 || key == 0xE0)
    {
        const int special = 0x100 + _getch();
        return special == kUpKey || special == kDownKey ? std::optional(special) : std::nullopt;
    }
    return key;
}

class Menu
{
  public:
    // Uses `manager` for as long as this exists.
    explicit Menu(ControllerManager& manager) : manager_(&manager) {}

    // False if the user wants to quit.
    [[nodiscard]] bool HandleKey(int key);
    void Update();
    [[nodiscard]] std::string Format() const;

  private:
    void UseNumber(unsigned number, ControllerList::NextKey purpose);
    void ChangeVolume(int key);
    void Move(bool down);

    ControllerManager* manager_;
    ControllerManager::PageState page_;
};

bool Menu::HandleKey(int key)
{
    using enum ControllerList::NextKey;
    page_.message.clear();
    if (key == kUpKey || key == kDownKey)
    {
        Move(key == kDownKey); // A question such as which one to delete stays open.
        return true;
    }
    const auto purpose = std::exchange(page_.nextKey, Toggles);
    if (purpose == ShowsInformation)
    {
        page_.details = 0;
    }
    if (key >= '1' && key <= '9')
    {
        UseNumber(static_cast<unsigned>(key - '0'), purpose);
        return true;
    }
    if (key == kEnterKey)
    {
        if (page_.selected != 0)
        {
            UseNumber(page_.selected, purpose);
        }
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
        page_.nextKey = Deletes;
    }
    else if (key == 'i' || key == 'I')
    {
        page_.nextKey = ShowsInformation;
    }
    else if (key == 'h' || key == 'H')
    {
        page_.nextKey = TogglesSound;
    }
    else if (key == '+' || key == '=' || key == '-') // Often + needs Shift, and = is that key.
    {
        ChangeVolume(key);
    }
    else if (key == 's' || key == 'S')
    {
        manager_->ToggleSearch();
    }
    return key != 'q' && key != 'Q';
}

void Menu::UseNumber(unsigned number, ControllerList::NextKey purpose)
{
    switch (purpose)
    {
    case ControllerList::NextKey::Toggles:
        manager_->Toggle(number);
        break;
    case ControllerList::NextKey::Deletes:
        manager_->Delete(number);
        break;
    case ControllerList::NextKey::ShowsInformation:
        page_.details = number;
        break;
    case ControllerList::NextKey::TogglesSound:
        manager_->ToggleSound(number);
        break;
    }
}

void Menu::Move(bool down)
{
    page_.selected = MoveSelection(manager_->View().controllers, page_.selected, down);
    if (page_.details != 0)
    {
        page_.details = page_.selected; // The information follows the mark.
    }
}

void Menu::ChangeVolume(int key)
{
    const unsigned old = manager_->Volume();
    if (key == '-' && old == 0)
    {
        return;
    }
    manager_->SetVolume(key == '-' ? old - 1 : old + 1);
    if (const unsigned volume = manager_->Volume(); volume != old)
    {
        // Also shown while no sound is on, because it counts for the next time.
        page_.message =
            std::format("Headphone volume set to {} of {}", volume, audio::kMaximumVolume);
    }
}

void Menu::Update()
{
    manager_->Update();
    if (auto message = manager_->TakeMessage(); !message.empty())
    {
        page_.message = std::move(message);
    }
    page_.selected = KeepSelection(manager_->View().controllers, page_.selected);
}

std::string Menu::Format() const
{
    return manager_->FormatPage(page_);
}

} // namespace

std::expected<void, std::string> RunMenu()
{
    const auto instance = SingleInstance::Acquire();
    if (!instance)
    {
        return std::unexpected(std::string(kAlreadyRunning));
    }
    Notifier notifier;
    auto manager =
        ControllerManager::Start([&notifier](const std::string& title, const std::string& text) {
            // If Windows refuses, the page still shows the warning.
            static_cast<void>(notifier.Show(title, text));
        });
    if (!manager)
    {
        return std::unexpected(manager.error());
    }
    MenuScreen screen;
    if (!screen.IsReady())
    {
        return std::unexpected("the menu needs a console window; see --help for the options");
    }
    Menu menu(**manager);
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
    screen.Show("Disconnecting...\n");
    manager->reset(); // Waits, while the page still says so.
    return {};
}

} // namespace switch2::emulation
