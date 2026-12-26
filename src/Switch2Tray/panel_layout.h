#pragma once

#include "tray_menu.h"

#include "switch2/sessions/controller_manager.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace switch2::tray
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
    CentredText, // Faint too, but larger.
    FaintText,
    Heading, // Of a group of controllers.
    Warning, // Text that stands out.
    Name,    // Of a controller. Cut off if it is too long.
    Line,
    Progress, // A line that moves while the search runs.
    Button,
    SmallButton,
    BackButton,    // Only a picture, like the next four.
    RefreshButton, // Starts a search.
    StopButton,    // Ends it.
    EditButton,
    DeleteButton,
    Row,     // A dot in `colour`, then `text`, and below it `addressLine` and `detail` if it has
             // them. The last one stands out if `on`.
    TextBox, // Starts with `text`. Its command is the one that opened it.
    Switch,  // A label with an on/off switch.
    Slider,  // From zero to `maximum`.
};

struct PanelBattery
{
    unsigned percent{};
    bool charging{};
    bool low{};

    bool operator==(const PanelBattery&) const = default;
};

struct PanelItem
{
    PanelPart part{};
    PanelRect place;
    std::string text;
    std::string note; // Faint, beside the text of a row.
    std::string addressLine;
    std::string detail;
    std::optional<PanelBattery> battery; // At the right of a row.
    std::optional<TrayCommand> command;  // The user can pick only items with one.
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
        Controller, // The information and settings of one that is in use.
    };
    // What the settings ask about a controller.
    enum class Question : std::uint8_t
    {
        None,
        Name,
        Delete,
    };
    Kind kind{};
    std::uint64_t address{}; // Of the controller of the page or the question.
    Question question{};

    bool operator==(const PanelPage&) const = default;
};

// The page after the user picked `command`.
[[nodiscard]] PanelPage NextPage(PanelPage page, const TrayCommand& command);
// The same page, or without what is about a controller that is gone or no longer in use.
[[nodiscard]] PanelPage KeepPage(PanelPage page,
                                 const sessions::ControllerManager::Overview& overview);

// `message` is the result of what the user did last, or empty.
[[nodiscard]] PanelContent LayOutPanel(const sessions::ControllerManager::Overview& overview,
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

// From left to right.
struct PanelRange
{
    float left{};
    float right{};
};
// Where the moving part of a Progress is, this long after any fixed moment.
[[nodiscard]] PanelRange MovingPartOf(const PanelItem& progress, std::chrono::milliseconds time);
// Where the middle of a slider's knob can be.
[[nodiscard]] PanelRange RangeOf(const PanelItem& slider);
[[nodiscard]] unsigned SliderValueAt(const PanelItem& slider, float x);

} // namespace switch2::tray
