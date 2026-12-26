#include "panel_layout.h"

#include "battery_warning.h"
#include "controller_list.h"
#include "controller_manager.h"
#include "session_status.h"
#include "tray_menu.h"
#include "wanted_controllers.h"

#include "switch2/bluetooth/types.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace switch2::emulation
{
namespace
{

constexpr float kMargin = 16.0F;
constexpr float kRight = kPanelWidth - kMargin;
constexpr float kTextHeight = 20.0F;
constexpr float kControlHeight = 30.0F;
constexpr float kRowHeight = 46.0F;
constexpr float kIconSize = 30.0F;
constexpr float kSmallHeight = 24.0F;
constexpr float kButtonWidth = 84.0F;
constexpr float kGap = 8.0F;
constexpr float kKnobRadius = 8.0F;

// Adds items from the top down.
class Builder
{
  public:
    void AddText(PanelPart part, std::string text, unsigned lines = 1)
    {
        Add({.part = part, .text = std::move(text)}, kTextHeight * static_cast<float>(lines));
    }
    // Below the last item.
    void Add(PanelItem item, float height, float left = kMargin, float right = kRight)
    {
        AddBeside(std::move(item), height, left, right);
        Skip(height);
    }
    // The next item starts at the same height.
    void AddBeside(PanelItem item, float height, float left, float right)
    {
        item.place = {.left = left,
                      .top = content_.height,
                      .right = right,
                      .bottom = content_.height + height};
        content_.items.push_back(std::move(item));
    }
    void AddLine()
    {
        Skip(kGap);
        Add({.part = PanelPart::Line}, 1.0F);
        Skip(kGap);
    }
    void Skip(float height)
    {
        content_.height += height;
    }
    [[nodiscard]] PanelContent Finish()
    {
        return std::move(content_);
    }

  private:
    PanelContent content_{.height = kGap + 4.0F};
};

TrayCommand CommandFor(TrayAction action, const ControllerView& controller)
{
    return {.action = action, .number = controller.number, .address = controller.address};
}

TrayColour ColourOf(const ControllerView& controller)
{
    if (HasLowBattery(controller))
    {
        return TrayColour::Red;
    }
    if (IsConnected(controller))
    {
        return TrayColour::Green;
    }
    return controller.session ? TrayColour::Amber : TrayColour::Grey;
}

bool IsWaiting(const ControllerView& controller)
{
    return controller.session && !controller.session->stopping &&
           controller.session->state == SessionState::Waiting;
}

// One short line.
std::string Summarise(const ControllerView& controller)
{
    if (controller.session && IsWaiting(controller))
    {
        return controller.session->attached ? "Connection lost. Hold its sync button"
                                            : "Hold its sync button to connect";
    }
    std::string text(DescribeState(controller));
    text.front() = static_cast<char>(text.front() - 'a' + 'A'); // They are all in English.
    if (controller.session && IsConnected(controller) && controller.session->attached &&
        controller.session->power)
    {
        text += std::format(", battery {}%", BatteryPercent(*controller.session->power));
    }
    return text;
}

PanelItem MakeRow(const ControllerView& controller, std::optional<TrayCommand> command)
{
    return {.part = PanelPart::Row,
            .text = std::format("Controller {}", controller.number),
            .detail = Summarise(controller),
            .command = command,
            .on = IsWaiting(controller) || HasLowBattery(controller),
            .colour = ColourOf(controller)};
}

void AddProblem(Builder& builder, const ControllerView& controller)
{
    if (controller.session && !controller.session->problem.empty())
    {
        builder.AddText(PanelPart::Warning, "Problem: " + controller.session->problem, 2);
    }
}

void AddHeader(Builder& builder, std::string title)
{
    builder.AddBeside({.part = PanelPart::BackButton,
                       .text = "Back",
                       .command = TrayCommand{.action = TrayAction::GoBack}},
                      kIconSize, kMargin - kGap, kMargin - kGap + kIconSize);
    builder.Add({.part = PanelPart::Title, .text = std::move(title)}, kIconSize,
                kMargin + kIconSize);
    builder.Skip(kGap);
}

void AddMessage(Builder& builder, std::string_view message)
{
    if (!message.empty())
    {
        builder.AddText(PanelPart::Warning, std::string(message), 2);
    }
}

void AddControllers(Builder& builder, const ControllerManager::Overview& overview)
{
    if (!overview.problem.empty())
    {
        builder.AddText(PanelPart::Warning, "Problem: " + overview.problem, 2);
    }
    for (const auto& controller : overview.controllers)
    {
        const bool isStopping = controller.session && controller.session->stopping;
        builder.AddBeside(MakeRow(controller, isStopping ? std::nullopt
                                                         : std::optional(CommandFor(
                                                               TrayAction::Toggle, controller))),
                          kRowHeight, kMargin - kGap, kRight - kIconSize);
        builder.Add({.part = PanelPart::SettingsButton,
                     .text = std::format("Settings of controller {}", controller.number),
                     .command = CommandFor(TrayAction::OpenController, controller)},
                    kRowHeight, kRight + kGap - kIconSize, kRight + kGap);
        AddProblem(builder, controller);
    }
    if (overview.controllers.empty())
    {
        builder.AddText(PanelPart::Text,
                        "To add a controller, hold its sync button until the lights sweep.", 2);
    }
}

void AddMainHeader(Builder& builder, const ControllerManager::Overview& overview)
{
    constexpr float kButtonLeft = kRight + kGap - kIconSize;
    constexpr float kStateLeft = kButtonLeft - 76.0F;
    builder.AddBeside({.part = PanelPart::Title, .text = "Controllers"}, kIconSize, kMargin,
                      kStateLeft);
    if (!overview.bluetoothOff)
    {
        if (overview.search != SearchState::Off)
        {
            builder.AddBeside({.part = PanelPart::FaintText, .text = "Searching..."}, kIconSize,
                              kStateLeft, kButtonLeft);
        }
        // While nothing is connected it always searches, so there is nothing to start or stop.
        builder.AddBeside(
            {.part = PanelPart::RefreshButton,
             .text = "Search for controllers",
             .command = overview.search == SearchState::Automatic
                            ? std::nullopt
                            : std::optional(TrayCommand{.action = TrayAction::ToggleSearch})},
            kIconSize, kButtonLeft, kRight + kGap);
    }
    builder.Skip(kIconSize);
}

PanelContent LayOutMain(const ControllerManager::Overview& overview, std::string_view message)
{
    Builder builder;
    AddMainHeader(builder, overview);
    builder.Skip(kGap / 2.0F);
    if (overview.bluetoothOff)
    {
        builder.AddText(PanelPart::Text, "Bluetooth is turned off");
    }
    else
    {
        AddControllers(builder, overview);
        AddMessage(builder, message);
    }
    builder.AddLine();
    builder.AddBeside({.part = PanelPart::SmallButton,
                       .text = "Settings",
                       .command = TrayCommand{.action = TrayAction::OpenSettings}},
                      kSmallHeight, kMargin - kGap, kMargin + 52.0F);
    builder.Add({.part = PanelPart::SmallButton,
                 .text = "Quit",
                 .command = TrayCommand{.action = TrayAction::Quit}},
                kSmallHeight, kRight - 32.0F, kRight + kGap);
    builder.Skip(kGap);
    return builder.Finish();
}

PanelContent LayOutSettings(const ControllerManager::Overview& overview, std::string_view message,
                            bool startsWithWindows)
{
    Builder builder;
    AddHeader(builder, "Settings");
    for (const auto& controller : overview.controllers)
    {
        builder.Add(MakeRow(controller, CommandFor(TrayAction::OpenController, controller)),
                    kRowHeight, kMargin - kGap, kRight + kGap);
    }
    if (!overview.controllers.empty())
    {
        builder.AddLine();
    }
    builder.Add({.part = PanelPart::Switch,
                 .text = "Start with Windows",
                 .command = TrayCommand{.action = TrayAction::ToggleStartup},
                 .on = startsWithWindows},
                kControlHeight);
    AddMessage(builder, message);
    builder.Skip(kMargin);
    return builder.Finish();
}

void AddInformation(Builder& builder, const ControllerView& controller)
{
    if (controller.session && IsConnected(controller))
    {
        const auto& session = *controller.session;
        if (session.power)
        {
            const bool isLow = HasLowBattery(controller);
            builder.AddText(isLow ? PanelPart::Warning : PanelPart::FaintText,
                            std::format("Battery: {}%{}{}", BatteryPercent(*session.power),
                                        session.power->charging ? ", charging" : "",
                                        isLow ? ". Charge it soon." : ""));
        }
        if (!session.firmware.empty())
        {
            builder.AddText(PanelPart::FaintText, "Firmware: " + session.firmware);
        }
    }
    builder.AddText(PanelPart::FaintText,
                    "Address: " + bluetooth::FormatAddress(controller.address,
                                                           bluetooth::AddressDisplay::Full));
}

void AddDelete(Builder& builder, const ControllerView& controller, bool asks)
{
    const float left = kRight - kButtonWidth;
    if (!asks)
    {
        builder.Add({.part = PanelPart::Button,
                     .text = "Delete",
                     .command = CommandFor(TrayAction::AskToDelete, controller)},
                    kControlHeight, left);
        return;
    }
    // Cancel takes the place of the first button, so that a double click deletes nothing.
    builder.AddBeside({.part = PanelPart::Text, .text = "Delete it?"}, kControlHeight, kMargin,
                      left - kGap - kButtonWidth - kGap);
    builder.AddBeside({.part = PanelPart::Button,
                       .text = "Delete",
                       .command = CommandFor(TrayAction::Delete, controller)},
                      kControlHeight, left - kGap - kButtonWidth, left - kGap);
    builder.Add({.part = PanelPart::Button,
                 .text = "Cancel",
                 .command = CommandFor(TrayAction::CancelDelete, controller)},
                kControlHeight, left);
}

PanelContent LayOutController(const ControllerView& controller, unsigned maximumVolume,
                              bool asksToDelete, std::string_view message)
{
    Builder builder;
    AddHeader(builder, std::format("Controller {}", controller.number));
    builder.Add({.part = PanelPart::Switch,
                 .text = "Play this PC's sound in its headphones",
                 .command = CommandFor(TrayAction::ToggleSound, controller),
                 .on = WantsSound(controller)},
                kControlHeight);
    if (controller.session && IsConnected(controller) &&
        controller.session->sound == SoundState::NeedsHeadphones)
    {
        builder.AddText(PanelPart::FaintText, "Plug wired headphones into the controller.");
    }
    builder.Skip(kGap);
    builder.AddBeside({.part = PanelPart::Text, .text = "Volume"}, kControlHeight, kMargin,
                      kMargin + 60.0F);
    builder.Add({.part = PanelPart::Slider,
                 .text = "Volume",
                 .command = CommandFor(TrayAction::SetVolume, controller),
                 .value = controller.volume,
                 .maximum = maximumVolume},
                kControlHeight, kMargin + 60.0F);
    builder.AddLine();
    AddInformation(builder, controller);
    AddProblem(builder, controller);
    AddMessage(builder, message);
    builder.AddLine();
    AddDelete(builder, controller, asksToDelete);
    builder.Skip(kMargin);
    return builder.Finish();
}

// The volume of a slider changes, but it stays the same control.
bool IsSameControl(const std::optional<TrayCommand>& one, const TrayCommand& other)
{
    return one && one->action == other.action && one->number == other.number &&
           one->address == other.address;
}

PanelPage PageBefore(const PanelPage& page)
{
    return {.kind = page.fromSettings ? PanelPage::Kind::Settings : PanelPage::Kind::Main};
}

} // namespace

bool PanelRect::Contains(float x, float y) const
{
    return x >= left && x < right && y >= top && y < bottom;
}

PanelPage NextPage(PanelPage page, const TrayCommand& command)
{
    switch (command.action)
    {
    case TrayAction::OpenSettings:
        return {.kind = PanelPage::Kind::Settings};
    case TrayAction::OpenController:
        return {.kind = PanelPage::Kind::Controller,
                .address = command.address,
                .fromSettings = page.kind == PanelPage::Kind::Settings};
    case TrayAction::GoBack:
        return PageBefore(page);
    case TrayAction::AskToDelete:
        page.asksToDelete = true;
        return page;
    default:
        page.asksToDelete = false; // The user did something else.
        return page;
    }
}

PanelPage KeepPage(PanelPage page, const ControllerManager::Overview& overview)
{
    const bool isGone =
        page.kind == PanelPage::Kind::Controller &&
        !std::ranges::contains(overview.controllers, page.address, &ControllerView::address);
    return isGone ? PageBefore(page) : page;
}

PanelContent LayOutPanel(const ControllerManager::Overview& overview, const PanelPage& page,
                         std::string_view message, bool startsWithWindows)
{
    const auto shown = KeepPage(page, overview);
    if (shown.kind == PanelPage::Kind::Settings)
    {
        return LayOutSettings(overview, message, startsWithWindows);
    }
    const auto controller =
        std::ranges::find(overview.controllers, shown.address, &ControllerView::address);
    if (shown.kind == PanelPage::Kind::Controller && controller != overview.controllers.end())
    {
        return LayOutController(*controller, overview.maximumVolume, shown.asksToDelete, message);
    }
    return LayOutMain(overview, message);
}

const PanelItem* FindControl(const PanelContent& content, float x, float y)
{
    const auto found = std::ranges::find_if(content.items, [x, y](const PanelItem& item) {
        return item.command && item.place.Contains(x, y);
    });
    return found == content.items.end() ? nullptr : &*found;
}

const PanelItem* FindControl(const PanelContent& content, const TrayCommand& command)
{
    const auto found = std::ranges::find_if(content.items, [&command](const PanelItem& item) {
        return IsSameControl(item.command, command);
    });
    return found == content.items.end() ? nullptr : &*found;
}

std::optional<TrayCommand> NextControl(const PanelContent& content,
                                       const std::optional<TrayCommand>& from, bool forward)
{
    std::vector<TrayCommand> commands;
    std::optional<std::size_t> here;
    for (const auto& item : content.items)
    {
        if (item.command)
        {
            if (from && IsSameControl(item.command, *from))
            {
                here = commands.size();
            }
            commands.push_back(*item.command);
        }
    }
    if (commands.empty())
    {
        return std::nullopt;
    }
    if (!here)
    {
        return forward ? commands.front() : commands.back();
    }
    const std::size_t step = forward ? 1 : commands.size() - 1;
    return commands.at((*here + step) % commands.size());
}

SliderRange RangeOf(const PanelItem& slider)
{
    return {.left = slider.place.left + kKnobRadius, .right = slider.place.right - kKnobRadius};
}

unsigned SliderValueAt(const PanelItem& slider, float x)
{
    const auto [left, right] = RangeOf(slider);
    const float part = std::clamp((x - left) / (right - left), 0.0F, 1.0F);
    return static_cast<unsigned>(std::lround(part * static_cast<float>(slider.maximum)));
}

} // namespace switch2::emulation
