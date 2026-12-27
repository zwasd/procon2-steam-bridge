#include "tray.h"

#include "notification.h"
#include "panel_layout.h"
#include "startup.h"
#include "tray_menu.h"
#include "tray_panel.h"
#include "tray_picture.h"

#include "switch2/sessions/controller_list.h"
#include "switch2/sessions/controller_manager.h"
#include "switch2/sessions/wanted_controllers.h"

#include <windows.h>

#include <shellapi.h>

#include <winrt/base.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace switch2::tray
{
namespace
{

constexpr const wchar_t* kTrayProperty = L"ProCon2SteamBridgeTray"; // The window's Tray object.
constexpr UINT kIconMessage = WM_APP + 1;
constexpr UINT kIconId = 1;
constexpr UINT_PTR kTimerId = 1;
constexpr UINT kTimerMilliseconds = 250;

template <auto Close> struct Closer
{
    template <typename Handle> void operator()(Handle handle) const
    {
        Close(handle);
    }
};
using Icon = std::unique_ptr<std::remove_pointer_t<HICON>, Closer<DestroyIcon>>;
using Bitmap = std::unique_ptr<std::remove_pointer_t<HBITMAP>, Closer<DeleteObject>>;
using PopupMenu = std::unique_ptr<std::remove_pointer_t<HMENU>, Closer<DestroyMenu>>;

// Nothing if Windows is out of memory.
Icon MakeIcon(TrayColour colour, unsigned size)
{
    const auto pixels = DrawTrayPicture(colour, size);
    const int side = static_cast<int>(size);
    const Bitmap picture(CreateBitmap(side, side, 1, 32, pixels.data()));
    // Ignored, because the picture says how opaque each pixel is, but it must exist.
    const std::vector<std::byte> noMask(static_cast<std::size_t>((size + 15) / 16) * 2 * size);
    const Bitmap mask(CreateBitmap(side, side, 1, 1, noMask.data()));
    ICONINFO information{.fIcon = TRUE, .hbmMask = mask.get(), .hbmColor = picture.get()};
    return Icon(CreateIconIndirect(&information));
}

// Windows would turn a single & into an underlined letter.
std::wstring MenuText(std::string_view text)
{
    std::string escaped;
    for (const char character : text)
    {
        escaped.append(character == '&' ? 2 : 1, character);
    }
    return std::wstring(winrt::to_hstring(escaped));
}

// Adds each command to `commands`. Its place there, counted from 1, is its ID in the menu.
PopupMenu MakeMenu(const std::vector<TrayItem>& items, std::vector<TrayCommand>& commands)
{
    PopupMenu menu(CreatePopupMenu());
    UINT position = 0;
    for (const auto& item : items)
    {
        auto text = MenuText(item.text);
        MENUITEMINFOW information{};
        information.cbSize = sizeof(information);
        information.fMask = MIIM_FTYPE | MIIM_STATE | MIIM_ID;
        information.fType = item.text.empty() ? MFT_SEPARATOR : MFT_STRING;
        information.fState = item.checked ? MFS_CHECKED : MFS_UNCHECKED;
        if (!item.text.empty())
        {
            information.fMask |= MIIM_STRING;
            information.dwTypeData = text.data();
        }
        PopupMenu submenu;
        if (!item.submenu.empty())
        {
            submenu = MakeMenu(item.submenu, commands);
            information.fMask |= MIIM_SUBMENU;
            information.hSubMenu = submenu.get();
        }
        else if (item.command)
        {
            commands.push_back(*item.command);
            information.wID = static_cast<UINT>(commands.size());
        }
        else
        {
            information.fState |= MFS_DISABLED;
        }
        if (InsertMenuItemW(menu.get(), position, TRUE, &information) != FALSE)
        {
            ++position;
            [[maybe_unused]] const HMENU owned = submenu.release(); // Now destroyed with `menu`.
        }
    }
    return menu;
}

class Tray
{
  public:
    Tray(HINSTANCE program, HWND window)
        : window_(window), panel_(program, [this](const TrayCommand& command) { Run(command); })
    {
    }
    ~Tray()
    {
        auto data = IconData();
        Shell_NotifyIconW(NIM_DELETE, &data);
    }
    Tray(const Tray&) = delete;
    Tray& operator=(const Tray&) = delete;
    Tray(Tray&&) = delete;
    Tray& operator=(Tray&&) = delete;

    [[nodiscard]] std::expected<void, std::string> Start(bool openPanel);
    // Nothing if Windows should handle the message itself.
    [[nodiscard]] std::optional<LRESULT> Handle(UINT message, WPARAM first, LPARAM second);

  private:
    [[nodiscard]] NOTIFYICONDATAW IconData() const;
    [[nodiscard]] bool AddIcon();
    void Refresh();
    void Notify(std::string_view title, std::string_view text);
    void OpenPanel();
    [[nodiscard]] PanelContent MakePanel() const;
    void OpenMenu(POINT place);
    void Run(const TrayCommand& command);
    // For the commands that are about a controller in the list.
    void RunForController(const TrayCommand& command);
    void Quit();

    HWND window_;
    UINT taskbarCreated_{RegisterWindowMessageW(L"TaskbarCreated")};
    Icon icon_;
    std::optional<TrayColour> colour_;
    std::string tooltip_;
    bool added_{};
    bool menuOpen_{};
    bool startsWithWindows_{StartsWithWindows()};
    PanelPage page_;
    std::string message_; // The result of what the user did last, or empty.
    TrayPanel panel_;
    std::unique_ptr<sessions::ControllerManager> manager_;
};

NOTIFYICONDATAW Tray::IconData() const
{
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = window_;
    data.uID = kIconId;
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    data.uCallbackMessage = kIconMessage;
    data.hIcon = icon_.get();
    // Windows defines this field in a union.
    data.uVersion = NOTIFYICON_VERSION_4; // NOLINT(cppcoreguidelines-pro-type-union-access)
    CopyText(tooltip_, data.szTip);
    return data;
}

bool Tray::AddIcon()
{
    auto data = IconData();
    added_ = Shell_NotifyIconW(NIM_ADD, &data) != FALSE &&
             Shell_NotifyIconW(NIM_SETVERSION, &data) != FALSE;
    return added_;
}

std::expected<void, std::string> Tray::Start(bool openPanel)
{
    auto manager = sessions::ControllerManager::Start(
        [this](const std::string& title, const std::string& text) { Notify(title, text); });
    if (!manager)
    {
        return std::unexpected(manager.error());
    }
    manager_ = std::move(*manager);
    Refresh();
    // At sign-in the taskbar may not be ready. It says so later, and Refresh tries again too.
    if (SetTimer(window_, kTimerId, kTimerMilliseconds, nullptr) == 0)
    {
        return std::unexpected("Windows could not start a timer");
    }
    if (openPanel)
    {
        OpenPanel();
    }
    return {};
}

void Tray::Refresh()
{
    manager_->SetWatched(panel_.IsOpen());
    manager_->Update();
    const auto overview = manager_->View();
    const auto colour = ChooseTrayColour(overview);
    auto tooltip = MakeTooltip(overview);
    const bool changed = colour != colour_ || tooltip != tooltip_;
    Icon old; // Destroyed only once Windows shows the new one.
    if (colour != colour_ || !icon_)
    {
        const int size = GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForSystem());
        old = std::exchange(icon_, MakeIcon(colour, static_cast<unsigned>(std::max(size, 16))));
        colour_ = colour;
    }
    tooltip_ = std::move(tooltip);
    if (!added_)
    {
        static_cast<void>(AddIcon());
    }
    else if (changed)
    {
        auto data = IconData();
        added_ = Shell_NotifyIconW(NIM_MODIFY, &data) != FALSE;
    }
    if (auto message = manager_->TakeMessage(); !message.empty())
    {
        message_ = std::move(message);
    }
    page_ = KeepPage(page_, overview);
    if (panel_.IsOpen())
    {
        panel_.Update(MakePanel());
    }
}

PanelContent Tray::MakePanel() const
{
    return LayOutPanel(manager_->View(), page_, message_, startsWithWindows_);
}

void Tray::OpenPanel()
{
    startsWithWindows_ = StartsWithWindows(); // Another program may have changed it.
    page_ = {};
    manager_->SetWatched(true);
    if (manager_->View().search == sessions::SearchState::Off)
    {
        manager_->ToggleSearch(); // A controller is connected, but there may be more.
    }
    NOTIFYICONIDENTIFIER identifier{};
    identifier.cbSize = sizeof(identifier);
    identifier.hWnd = window_;
    identifier.uID = kIconId;
    RECT icon{};
    if (FAILED(Shell_NotifyIconGetRect(&identifier, &icon)))
    {
        // Where the clock usually is.
        icon.left = icon.right = GetSystemMetrics(SM_CXSCREEN) - 1;
        icon.top = icon.bottom = GetSystemMetrics(SM_CYSCREEN) - 1;
    }
    panel_.Open({.x = (icon.left + icon.right) / 2, .y = (icon.top + icon.bottom) / 2},
                MakePanel());
}

void Tray::Notify(std::string_view title, std::string_view text)
{
    auto data = IconData();
    data.uFlags |= NIF_INFO;
    data.dwInfoFlags = NIIF_WARNING;
    CopyText(title, data.szInfoTitle);
    CopyText(text, data.szInfo);
    // Only for a low battery. If Windows refuses, the panel and the icon's colour still say it.
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

void Tray::OpenMenu(POINT place)
{
    if (std::exchange(menuOpen_, true))
    {
        return; // Windows still handles messages while the menu is open.
    }
    std::vector<TrayCommand> commands;
    const auto overview = manager_->View();
    const auto menu = MakeMenu(MakeTrayMenu(overview, startsWithWindows_), commands);
    // Without these two, the menu stays open after a click somewhere else.
    SetForegroundWindow(window_);
    const int picked = TrackPopupMenuEx(menu.get(), TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                        place.x, place.y, window_, nullptr);
    PostMessageW(window_, WM_NULL, 0, 0);
    menuOpen_ = false;
    if (picked > 0 && static_cast<std::size_t>(picked) <= commands.size())
    {
        const auto command = commands.at(static_cast<std::size_t>(picked) - 1);
        Run(command);
        const bool starts =
            command.action == TrayAction::Toggle || (command.action == TrayAction::ToggleSearch &&
                                                     overview.search == sessions::SearchState::Off);
        if (starts && manager_)
        {
            OpenPanel(); // It says what to do next, and searches.
        }
    }
}

void Tray::RunForController(const TrayCommand& command)
{
    const auto isSame = [&command](const sessions::ControllerView& controller) {
        return controller.number == command.number && controller.address == command.address;
    };
    if (!std::ranges::any_of(manager_->View().controllers, isSame))
    {
        return;
    }
    switch (command.action)
    {
    case TrayAction::Toggle:
        manager_->Toggle(command.number);
        break;
    case TrayAction::ToggleSound:
        manager_->ToggleSound(command.number);
        break;
    case TrayAction::Delete:
        manager_->Delete(command.number);
        break;
    case TrayAction::SetVolume:
        manager_->SetVolume(command.number, command.volume);
        break;
    case TrayAction::Rename:
        if (!manager_->Rename(command.number, panel_.EnteredText()))
        {
            message_ = "Another controller has that name. Choose a different one.";
            // Asks again. The text box keeps what the user typed.
            page_ = NextPage(page_, {.action = TrayAction::AskToRename,
                                     .number = command.number,
                                     .address = command.address});
        }
        break;
    default:
        break;
    }
}

void Tray::Run(const TrayCommand& command)
{
    if (!manager_)
    {
        return; // Windows is shutting down.
    }
    message_.clear();
    page_ = NextPage(page_, command);
    switch (command.action)
    {
    case TrayAction::Toggle:
    case TrayAction::ToggleSound:
    case TrayAction::Delete:
    case TrayAction::SetVolume:
    case TrayAction::Rename:
        RunForController(command);
        break;
    case TrayAction::ToggleSearch:
        manager_->ToggleSearch();
        break;
    case TrayAction::ToggleStartup:
        if (const auto changed = SetStartsWithWindows(!startsWithWindows_); !changed)
        {
            message_ = changed.error();
        }
        startsWithWindows_ = StartsWithWindows();
        break;
    case TrayAction::OpenSettings:
    case TrayAction::OpenController:
    case TrayAction::AskToRename:
    case TrayAction::AskToDelete:
    case TrayAction::Cancel:
    case TrayAction::GoBack:
        break;
    case TrayAction::Quit:
        Quit();
        return;
    }
    Refresh();
}

void Tray::Quit()
{
    KillTimer(window_, kTimerId);
    panel_.Close();
    manager_.reset(); // Waits until every controller is disconnected.
    PostQuitMessage(0);
}

std::optional<LRESULT> Tray::Handle(UINT message, WPARAM first, LPARAM second)
{
    if (message == WM_ENDSESSION && first != FALSE)
    {
        Quit(); // The user signs out. Windows may end the program after this message.
        return 0;
    }
    if (!manager_)
    {
        return std::nullopt;
    }
    if (message == taskbarCreated_) // Explorer restarted, which removed the icon.
    {
        added_ = false;
        Refresh();
        return 0;
    }
    if (message == kOpenPanelMessage)
    {
        OpenPanel();
        return 0;
    }
    if (message == WM_TIMER && first == kTimerId)
    {
        Refresh();
        return 0;
    }
    if (message == kIconMessage)
    {
        const auto event = LOWORD(second);
        if (event == NIN_SELECT || event == NIN_KEYSELECT)
        {
            if (!panel_.IsOpen() && !panel_.HasJustClosed())
            {
                OpenPanel();
            }
        }
        else if (event == WM_CONTEXTMENU)
        {
            // Signed, because a screen to the left of the main one has negative positions.
            OpenMenu({.x = static_cast<std::int16_t>(LOWORD(first)),
                      .y = static_cast<std::int16_t>(HIWORD(first))});
        }
        return 0;
    }
    return std::nullopt;
}

LRESULT CALLBACK HandleMessage(HWND window, UINT message, WPARAM first, LPARAM second) noexcept
{
    // An exception must not reach Windows.
    try
    {
        if (auto* const tray = static_cast<Tray*>(GetPropW(window, kTrayProperty)); tray != nullptr)
        {
            if (const auto result = tray->Handle(message, first, second); result)
            {
                return *result;
            }
        }
    }
    catch (...) // Those of WinRT are not of type std::exception.
    {
        PostQuitMessage(1); // RunTray reports it, and disconnects the controllers.
        return 0;
    }
    return DefWindowProcW(window, message, first, second);
}

// Never visible. It is an ordinary window, because Windows tells only those that the taskbar
// restarted or that the user signs out.
class HiddenWindow
{
  public:
    explicit HiddenWindow(HINSTANCE program) : window_(Create(program)) {}
    ~HiddenWindow()
    {
        if (window_ != nullptr)
        {
            DestroyWindow(window_);
        }
    }
    HiddenWindow(const HiddenWindow&) = delete;
    HiddenWindow& operator=(const HiddenWindow&) = delete;
    HiddenWindow(HiddenWindow&&) = delete;
    HiddenWindow& operator=(HiddenWindow&&) = delete;

    [[nodiscard]] HWND Get() const
    {
        return window_;
    }

  private:
    static HWND Create(HINSTANCE program)
    {
        WNDCLASSW information{};
        information.lpfnWndProc = HandleMessage;
        information.hInstance = program;
        information.lpszClassName = kTrayWindowClass;
        RegisterClassW(&information);
        return CreateWindowExW(WS_EX_TOOLWINDOW, kTrayWindowClass, L"ProCon2 Steam Bridge",
                               WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, program, nullptr);
    }

    HWND window_;
};

// Makes the window use `tray`, for as long as this exists.
class Attachment
{
  public:
    Attachment(HWND window, Tray& tray)
        : window_(window), done_(SetPropW(window, kTrayProperty, &tray) != FALSE)
    {
    }
    ~Attachment()
    {
        RemovePropW(window_, kTrayProperty);
    }
    Attachment(const Attachment&) = delete;
    Attachment& operator=(const Attachment&) = delete;
    Attachment(Attachment&&) = delete;
    Attachment& operator=(Attachment&&) = delete;

    [[nodiscard]] bool IsDone() const
    {
        return done_;
    }

  private:
    HWND window_;
    bool done_;
};

} // namespace

std::expected<void, std::string> RunTray(HINSTANCE program, bool openPanel)
{
    const HiddenWindow window(program);
    if (window.Get() == nullptr)
    {
        return std::unexpected("Windows could not create a window");
    }
    Tray tray(program, window.Get());
    const Attachment attachment(window.Get(), tray);
    if (!attachment.IsDone())
    {
        return std::unexpected("Windows is out of memory");
    }
    if (const auto started = tray.Start(openPanel); !started)
    {
        return started;
    }
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (message.wParam != 0)
    {
        return std::unexpected("an unexpected error stopped the program");
    }
    return {};
}

} // namespace switch2::tray
