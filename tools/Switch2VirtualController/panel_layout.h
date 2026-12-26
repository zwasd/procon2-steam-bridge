#pragma once

#include "controller_manager.h"
#include "tray_menu.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace switch2::emulation
{

// What is where in the panel that opens from the tray icon. Nothing here uses Windows, so that it
// can be tested. Sizes are in units of 1/96 inch, which Windows scales for each screen.

inline constexpr float kPanelWidth = 340.0F;

struct PanelRect
{
    float left{};
    float top{};
    float right{};
    float bottom{};

    [[nodiscard]] bool Contains(float x, float y) const;
    bool operator==(const PanelRect&) const = default;
};

enum class PanelPart : std::uint8_t
{
    Title,
    Text,
    FaintText,
    Warning, // Text that stands out.
    Line,
    Button,
    SmallButton,
    SettingsButton, // Only a picture.
    BackButton,     // The same.
    RefreshButton,  // The same. Faint while it cannot be picked.
    Row,            // A dot in `colour`, with `text` above `detail`. That stands out if `on`.
    Switch,         // A label with an on/off switch.
    Slider,         // From zero to `maximum`.
};

struct PanelItem
{
    PanelPart part{};
    PanelRect place;
    std::string text;
    std::string detail;
    std::optional<TrayCommand> command; // The user can pick only items with one.
    bool on{};
    unsigned value{};
    unsigned maximum{};
    TrayColour colour{};

    bool operator==(const PanelItem&) const = default;
};

struct PanelContent
{
    std::vector<PanelItem> items;
    float height{};

    bool operator==(const PanelContent&) const = default;
};

// What the panel shows. Main is what opens first.
struct PanelPage
{
    enum class Kind : std::uint8_t
    {
        Main,
        Settings,
        Controller, // The settings of one controller.
    };
    Kind kind{};
    std::uint64_t address{}; // Of that controller.
    bool fromSettings{};     // Where to go back to.
    bool asksToDelete{};

    bool operator==(const PanelPage&) const = default;
};

// The page after the user picked `command`.
[[nodiscard]] PanelPage NextPage(PanelPage page, const TrayCommand& command);
// The same page, or the one before it if its controller is gone.
[[nodiscard]] PanelPage KeepPage(PanelPage page, const ControllerManager::Overview& overview);

// `message` is the result of what the user did last, or empty.
[[nodiscard]] PanelContent LayOutPanel(const ControllerManager::Overview& overview,
                                       const PanelPage& page, std::string_view message,
                                       bool startsWithWindows);

// The item to pick at this place, or null.
[[nodiscard]] const PanelItem* FindControl(const PanelContent& content, float x, float y);
// The item for this command, or null. A slider has one command for all its values.
[[nodiscard]] const PanelItem* FindControl(const PanelContent& content, const TrayCommand& command);
// The control after or before this one, for the keyboard. After the last comes the first.
[[nodiscard]] std::optional<TrayCommand> NextControl(const PanelContent& content,
                                                     const std::optional<TrayCommand>& from,
                                                     bool forward);

// Where the middle of a slider's knob can be.
struct SliderRange
{
    float left{};
    float right{};
};
[[nodiscard]] SliderRange RangeOf(const PanelItem& slider);
[[nodiscard]] unsigned SliderValueAt(const PanelItem& slider, float x);

} // namespace switch2::emulation
