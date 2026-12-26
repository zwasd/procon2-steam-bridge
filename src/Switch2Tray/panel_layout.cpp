#include "panel_layout.h"

#include "tray_menu.h"

#include "switch2/bluetooth/types.h"
#include "switch2/sessions/battery_warning.h"
#include "switch2/sessions/controller_list.h"
#include "switch2/sessions/controller_manager.h"
#include "switch2/sessions/session_status.h"
#include "switch2/sessions/wanted_controllers.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace switch2::tray
{
namespace
{

constexpr float kMargin = 16.0F;
constexpr float kRight = kPanelWidth - kMargin;
constexpr float kTextHeight = 20.0F;
constexpr float kControlHeight = 30.0F;
constexpr float kRowHeight = 46.0F;
constexpr float kSettingsRowHeight = 54.0F; // Room for a question.
constexpr float kAnswerHeight = 26.0F;
constexpr float kAnswerWidth = 64.0F;
constexpr float kIconSize = 30.0F;
constexpr float kSmallHeight = 24.0F;
constexpr float kButtonWidth = 104.0F;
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
    PanelContent content_{.height = kGap};
};

TrayCommand CommandFor(TrayAction action, const sessions::ControllerView& controller)
{
    return {.action = action, .number = controller.number, .address = controller.address};
}

TrayColour ColourOf(const sessions::ControllerView& controller)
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

bool IsWaiting(const sessions::ControllerView& controller)
{
    return controller.session && !controller.session->stopping &&
           controller.session->state == sessions::SessionState::Waiting;
}

// One short line.
std::string Summarise(const sessions::ControllerView& controller)
{
    if (controller.session && IsWaiting(controller))
    {
        return controller.session->attached ? "Connection lost. Hold its sync button"
                                            : "Hold its sync button to connect";
    }
    std::string text(DescribeState(controller));
    text.front() = static_cast<char>(text.front() - 'a' + 'A'); // They are all in English.
    return text;
}

std::string AddressTextOf(const sessions::ControllerView& controller)
{
    return bluetooth::FormatAddress(controller.address, bluetooth::AddressDisplay::Full);
}

// Tells controllers without a name apart.
std::string NoteOf(const sessions::ControllerView& controller)
{
    return controller.name.empty() ? std::format("({})", AddressTextOf(controller)) : std::string();
}

std::optional<PanelBattery> BatteryOf(const sessions::ControllerView& controller)
{
    if (!controller.session || !IsConnected(controller) || !controller.session->power)
    {
        return std::nullopt;
    }
    const auto& power = *controller.session->power;
    return PanelBattery{.percent = sessions::BatteryPercent(power),
                        .charging = power.charging,
                        .low = HasLowBattery(controller)};
}

// Connects it, or shows more about one that is in use.
std::optional<TrayCommand> RowCommand(const sessions::ControllerView& controller)
{
    if (!controller.session)
    {
        return CommandFor(TrayAction::Toggle, controller);
    }
    if (controller.session->stopping)
    {
        return std::nullopt;
    }
    return CommandFor(TrayAction::OpenController, controller);
}

PanelItem MakeRow(const sessions::ControllerView& controller)
{
    return {.part = PanelPart::Row,
            .text = sessions::DisplayName(controller),
            .note = NoteOf(controller),
            .detail = Summarise(controller),
            .battery = BatteryOf(controller),
            .command = RowCommand(controller),
            .on = IsWaiting(controller),
            .colour = ColourOf(controller)};
}

void AddProblem(Builder& builder, const sessions::ControllerView& controller)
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

void AddHeading(Builder& builder, std::string text)
{
    builder.Skip(kGap);
    builder.AddText(PanelPart::Heading, std::move(text));
    builder.Skip(kGap / 2.0F);
}

void AddMessage(Builder& builder, std::string_view message)
{
    if (!message.empty())
    {
        builder.AddText(PanelPart::Warning, std::string(message), 2);
    }
}

// Those that were connected before, or the others.
void AddSection(Builder& builder, const sessions::ControllerManager::Overview& overview, bool saved)
{
    for (const auto& controller : overview.controllers)
    {
        if (controller.saved == saved)
        {
            builder.Add(MakeRow(controller), kRowHeight, kMargin - kGap, kRight + kGap);
            AddProblem(builder, controller);
        }
    }
}

bool HasAny(const sessions::ControllerManager::Overview& overview, bool saved)
{
    return std::ranges::contains(overview.controllers, saved, &sessions::ControllerView::saved);
}

void AddControllers(Builder& builder, const sessions::ControllerManager::Overview& overview)
{
    if (!overview.problem.empty())
    {
        builder.AddText(PanelPart::Warning, "Problem: " + overview.problem, 2);
    }
    if (HasAny(overview, true))
    {
        AddHeading(builder, "Your controllers");
        AddSection(builder, overview, true);
        builder.Skip(kGap);
    }
    AddHeading(builder, "New controllers");
    if (HasAny(overview, false))
    {
        AddSection(builder, overview, false);
    }
    else
    {
        const bool isSearching = overview.search != sessions::SearchState::Off;
        builder.Skip(kMargin);
        builder.AddText(PanelPart::CentredText,
                        isSearching
                            ? "To add a controller, hold its sync button until the lights sweep."
                            : "Not searching",
                        isSearching ? 2 : 1);
        builder.Skip(kMargin);
    }
}

void AddMainHeader(Builder& builder, const sessions::ControllerManager::Overview& overview)
{
    constexpr float kButtonLeft = kRight + kGap - kIconSize;
    constexpr float kProgressHeight = 3.0F;
    const bool isSearching =
        !overview.bluetoothOff && overview.search != sessions::SearchState::Off;
    builder.AddBeside({.part = PanelPart::Title, .text = "Controllers"}, kIconSize, kMargin,
                      kButtonLeft);
    if (!overview.bluetoothOff)
    {
        builder.AddBeside({.part = isSearching ? PanelPart::StopButton : PanelPart::RefreshButton,
                           .text = isSearching ? "Stop searching" : "Search for controllers",
                           .command = TrayCommand{.action = TrayAction::ToggleSearch}},
                          kIconSize, kButtonLeft, kRight + kGap);
    }
    builder.Skip(kIconSize + kGap); // As much as above the title.
    if (isSearching)
    {
        builder.AddBeside({.part = PanelPart::Progress}, kProgressHeight, 0.0F, kPanelWidth);
    }
    builder.Skip(kProgressHeight); // Always, so that nothing moves when the search ends.
}

PanelContent LayOutMain(const sessions::ControllerManager::Overview& overview,
                        std::string_view message)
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

// As high as a row, with two buttons at the right of the lower half.
void AddQuestion(Builder& builder, PanelItem question, std::string answer, TrayCommand command)
{
    constexpr float kCancelLeft = kRight + kGap - kAnswerWidth;
    constexpr float kAnswerLeft = kCancelLeft - kGap - kAnswerWidth;
    builder.Add(std::move(question), kAnswerHeight);
    builder.Skip(kSettingsRowHeight - (2.0F * kAnswerHeight));
    builder.AddBeside({.part = PanelPart::Button, .text = std::move(answer), .command = command},
                      kAnswerHeight, kAnswerLeft, kCancelLeft - kGap);
    command.action = TrayAction::Cancel;
    // It is under the button that asked, so that a double click deletes nothing.
    builder.Add({.part = PanelPart::Button, .text = "Cancel", .command = command}, kAnswerHeight,
                kCancelLeft, kRight + kGap);
}

void AddSavedController(Builder& builder, const sessions::ControllerView& controller,
                        PanelPage::Question question)
{
    const auto name = sessions::DisplayName(controller);
    switch (question)
    {
    case PanelPage::Question::Name:
        AddQuestion(builder,
                    {.part = PanelPart::TextBox,
                     .text = name,
                     .command = CommandFor(TrayAction::AskToRename, controller)},
                    "Save", CommandFor(TrayAction::Rename, controller));
        return;
    case PanelPage::Question::Delete:
        AddQuestion(builder, {.part = PanelPart::Name, .text = std::format("Delete {}?", name)},
                    "Delete", CommandFor(TrayAction::Delete, controller));
        return;
    case PanelPage::Question::None:
        break;
    }
    constexpr float kDeleteLeft = kRight + kGap - kIconSize;
    constexpr float kEditLeft = kDeleteLeft - kIconSize;
    builder.AddBeside(
        {.part = PanelPart::Row,
         .text = name,
         .note = NoteOf(controller),
         .addressLine = controller.name.empty() ? std::string() : AddressTextOf(controller),
         .colour = ColourOf(controller)},
        kSettingsRowHeight, kMargin - kGap, kEditLeft);
    constexpr float kSpace = (kSettingsRowHeight - kIconSize) / 2.0F;
    builder.Skip(kSpace);
    builder.AddBeside({.part = PanelPart::EditButton,
                       .text = "Edit name",
                       .command = CommandFor(TrayAction::AskToRename, controller)},
                      kIconSize, kEditLeft, kDeleteLeft);
    builder.AddBeside({.part = PanelPart::DeleteButton,
                       .text = "Delete",
                       .command = CommandFor(TrayAction::AskToDelete, controller)},
                      kIconSize, kDeleteLeft, kRight + kGap);
    builder.Skip(kSettingsRowHeight - kSpace);
}

PanelContent LayOutSettings(const sessions::ControllerManager::Overview& overview,
                            const PanelPage& page, std::string_view message, bool startsWithWindows)
{
    Builder builder;
    AddHeader(builder, "Settings");
    if (HasAny(overview, true))
    {
        AddHeading(builder, "Your controllers");
        for (const auto& controller : overview.controllers)
        {
            if (controller.saved)
            {
                AddSavedController(builder, controller,
                                   controller.address == page.address ? page.question
                                                                      : PanelPage::Question::None);
            }
        }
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

void AddInformation(Builder& builder, const sessions::ControllerView& controller)
{
    builder.AddText(IsWaiting(controller) ? PanelPart::Warning : PanelPart::FaintText,
                    Summarise(controller));
    if (controller.session && IsConnected(controller))
    {
        const auto& session = *controller.session;
        if (session.power)
        {
            const bool isLow = HasLowBattery(controller);
            builder.AddText(isLow ? PanelPart::Warning : PanelPart::FaintText,
                            std::format("Battery: {}%{}{}",
                                        sessions::BatteryPercent(*session.power),
                                        session.power->charging ? ", charging" : "",
                                        isLow ? ". Charge it soon." : ""));
        }
        if (!session.firmware.empty())
        {
            builder.AddText(PanelPart::FaintText, "Firmware: " + session.firmware);
        }
    }
    builder.AddText(PanelPart::FaintText, "Address: " + AddressTextOf(controller));
}

PanelContent LayOutController(const sessions::ControllerView& controller, unsigned maximumVolume,
                              std::string_view message)
{
    Builder builder;
    AddHeader(builder, sessions::DisplayName(controller));
    AddInformation(builder, controller);
    AddProblem(builder, controller);
    builder.AddLine();
    builder.Add({.part = PanelPart::Switch,
                 .text = "Play this PC's sound in its headphones",
                 .command = CommandFor(TrayAction::ToggleSound, controller),
                 .on = WantsSound(controller)},
                kControlHeight);
    if (controller.session && IsConnected(controller) &&
        controller.session->sound == sessions::SoundState::NeedsHeadphones)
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
    AddMessage(builder, message);
    builder.AddLine();
    if (controller.session && !controller.session->stopping)
    {
        builder.Add({.part = PanelPart::Button,
                     .text = IsWaiting(controller) ? "Stop waiting" : "Disconnect",
                     .command = CommandFor(TrayAction::Toggle, controller)},
                    kControlHeight, kRight - kButtonWidth);
    }
    builder.Skip(kMargin);
    return builder.Finish();
}

// The volume of a slider changes, but it stays the same control.
bool IsSameControl(const std::optional<TrayCommand>& one, const TrayCommand& other)
{
    return one && one->action == other.action && one->number == other.number &&
           one->address == other.address;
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
        return {.kind = PanelPage::Kind::Controller, .address = command.address};
    case TrayAction::Toggle: // The list shows what happens.
    case TrayAction::GoBack:
        return {};
    case TrayAction::AskToRename:
        return {.kind = PanelPage::Kind::Settings,
                .address = command.address,
                .question = PanelPage::Question::Name};
    case TrayAction::AskToDelete:
        return {.kind = PanelPage::Kind::Settings,
                .address = command.address,
                .question = PanelPage::Question::Delete};
    default:
        if (page.question != PanelPage::Question::None)
        {
            return {.kind = page.kind}; // It was answered, or the user did something else.
        }
        return page;
    }
}

PanelPage KeepPage(PanelPage page, const sessions::ControllerManager::Overview& overview)
{
    const auto controller =
        std::ranges::find(overview.controllers, page.address, &sessions::ControllerView::address);
    const bool isListed = controller != overview.controllers.end();
    if (page.kind == PanelPage::Kind::Controller && !(isListed && controller->session))
    {
        return {};
    }
    if (page.question != PanelPage::Question::None && !(isListed && controller->saved))
    {
        return {.kind = page.kind};
    }
    return page;
}

PanelContent LayOutPanel(const sessions::ControllerManager::Overview& overview,
                         const PanelPage& page, std::string_view message, bool startsWithWindows)
{
    const auto shown = KeepPage(page, overview);
    if (shown.kind == PanelPage::Kind::Settings)
    {
        return LayOutSettings(overview, shown, message, startsWithWindows);
    }
    const auto controller =
        std::ranges::find(overview.controllers, shown.address, &sessions::ControllerView::address);
    if (shown.kind == PanelPage::Kind::Controller && controller != overview.controllers.end())
    {
        return LayOutController(*controller, overview.maximumVolume, message);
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

PanelRange MovingPartOf(const PanelItem& progress, std::chrono::milliseconds time)
{
    constexpr std::chrono::milliseconds kRound{1800};
    constexpr float kLength = 0.4F; // Of the whole line.
    const float part =
        static_cast<float>((time % kRound).count()) / static_cast<float>(kRound.count());
    const float eased = part * part * (3.0F - (2.0F * part)); // Slower at both ends.
    const float start = (eased * (1.0F + kLength)) - kLength;
    const auto& place = progress.place;
    const float width = place.right - place.left;
    return {.left = place.left + (std::max(start, 0.0F) * width),
            .right = place.left + (std::min(start + kLength, 1.0F) * width)};
}

PanelRange RangeOf(const PanelItem& slider)
{
    return {.left = slider.place.left + kKnobRadius, .right = slider.place.right - kKnobRadius};
}

unsigned SliderValueAt(const PanelItem& slider, float x)
{
    const auto [left, right] = RangeOf(slider);
    const float part = std::clamp((x - left) / (right - left), 0.0F, 1.0F);
    return static_cast<unsigned>(std::lround(part * static_cast<float>(slider.maximum)));
}

} // namespace switch2::tray
