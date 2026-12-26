#include "panel_layout.h"

#include "tray_menu.h"

#include "switch2/protocol/input_report.h"
#include "switch2/sessions/controller_manager.h"
#include "switch2/sessions/session_status.h"
#include "switch2/sessions/wanted_controllers.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include <gtest/gtest.h>

namespace switch2::tray
{
namespace
{

using Overview = sessions::ControllerManager::Overview;

constexpr std::uint64_t kAddress = 0x010203040A0B;
constexpr TrayCommand kQuit{.action = TrayAction::Quit};
constexpr TrayCommand kSettings{.action = TrayAction::OpenSettings};
constexpr TrayCommand kBack{.action = TrayAction::GoBack};
constexpr PanelPage kSettingsPage{.kind = PanelPage::Kind::Settings};
constexpr PanelPage kControllerPage{.kind = PanelPage::Kind::Controller, .address = kAddress};

constexpr TrayCommand For(TrayAction action)
{
    return {.action = action, .number = 2, .address = kAddress};
}

Overview WithSession(std::optional<sessions::SessionView> session)
{
    return {.controllers = {{.number = 2,
                             .address = kAddress,
                             .saved = true,
                             .volume = 3,
                             .session = std::move(session)}},
            .maximumVolume = 10};
}

sessions::SessionView Connected(unsigned level = 8)
{
    return {.state = sessions::SessionState::Connected,
            .attached = true,
            .power = protocol::PowerState{.level = level}};
}

// Null if no item contains this text.
const PanelItem* FindText(const PanelContent& content, std::string_view text)
{
    for (const auto& item : content.items)
    {
        if (item.text.contains(text) || item.note.contains(text) ||
            item.addressLine.contains(text) || item.detail.contains(text))
        {
            return &item;
        }
    }
    return nullptr;
}

void ExpectInsideAndApart(const PanelContent& content)
{
    for (std::size_t i = 0; i < content.items.size(); ++i)
    {
        const auto& place = content.items.at(i).place;
        EXPECT_GE(place.left, 0.0F);
        EXPECT_LE(place.right, kPanelWidth);
        EXPECT_GT(place.right, place.left);
        EXPECT_LE(place.bottom, content.height);
        for (std::size_t other = i + 1; other < content.items.size(); ++other)
        {
            const auto& next = content.items.at(other).place;
            const bool overlaps = place.left < next.right && next.left < place.right &&
                                  place.top < next.bottom && next.top < place.bottom;
            EXPECT_FALSE(overlaps)
                << content.items.at(i).text << " and " << content.items.at(other).text;
        }
    }
}

TEST(PanelLayoutTest, KeepsEverythingInsideAndControlsApart)
{
    auto session = Connected(1);
    session.sound = sessions::SoundState::NeedsHeadphones;
    session.problem = "it broke";
    session.firmware = "2.1.4";
    auto overview = WithSession(session);
    overview.controllers.push_back({.number = 3, .address = 0x20});
    overview.problem = "no adapter";
    overview.search = sessions::SearchState::Off;
    const auto naming = NextPage(kSettingsPage, For(TrayAction::AskToRename));
    const auto deleting = NextPage(kSettingsPage, For(TrayAction::AskToDelete));
    for (const auto search : {sessions::SearchState::Off, sessions::SearchState::Automatic})
    {
        overview.search = search;
        for (const auto& page : {PanelPage{}, kSettingsPage, kControllerPage, naming, deleting})
        {
            ExpectInsideAndApart(LayOutPanel(overview, page, "Something happened", true));
        }
    }
}

TEST(PanelLayoutTest, ConnectsOrOpensAControllerFromItsRow)
{
    const auto toggle = For(TrayAction::Toggle);
    const auto open = For(TrayAction::OpenController);
    const auto idle = LayOutPanel(WithSession(std::nullopt), {}, "", false);
    ASSERT_NE(FindControl(idle, toggle), nullptr);
    EXPECT_EQ(FindControl(idle, toggle)->detail, "Not connected");
    EXPECT_EQ(FindControl(idle, toggle)->note, "(01:02:03:04:0A:0B)");
    EXPECT_FALSE(FindControl(idle, toggle)->battery.has_value());
    EXPECT_EQ(FindControl(idle, open), nullptr);

    const auto waiting = LayOutPanel(WithSession(sessions::SessionView{}), {}, "", false);
    EXPECT_NE(FindText(waiting, "Hold its sync button"), nullptr);

    const auto connected = LayOutPanel(WithSession(Connected()), {}, "", false);
    EXPECT_EQ(FindControl(connected, toggle), nullptr);
    ASSERT_NE(FindControl(connected, open), nullptr);
    EXPECT_EQ(FindControl(connected, open)->detail, "Connected");
    EXPECT_EQ(FindControl(connected, open)->battery, PanelBattery{.percent = 89});
    const auto low = LayOutPanel(WithSession(Connected(1)), {}, "", false);
    EXPECT_TRUE(FindControl(low, open)->battery.value_or(PanelBattery{}).low);

    auto stopping = Connected();
    stopping.stopping = true;
    const auto ending = LayOutPanel(WithSession(stopping), {}, "", false);
    EXPECT_EQ(FindControl(ending, toggle), nullptr);
    EXPECT_EQ(FindControl(ending, open), nullptr);
}

TEST(PanelLayoutTest, SeparatesYourControllersFromNewOnes)
{
    auto overview = WithSession(std::nullopt);
    overview.controllers.front().name = "Blue pad";
    const auto onlyOld = LayOutPanel(overview, {}, "", false);
    EXPECT_NE(FindText(onlyOld, "hold its sync button"), nullptr);
    // The new one comes last, although its number is lower.
    overview.controllers.insert(overview.controllers.begin(), {.number = 1, .address = 0x20});
    const auto both = LayOutPanel(overview, {}, "", false);
    const auto top = [&both](std::string_view text) { return FindText(both, text)->place.top; };
    EXPECT_LT(top("Your controllers"), top("Blue pad"));
    EXPECT_LT(top("Blue pad"), top("New controllers"));
    EXPECT_LT(top("New controllers"), top("Controller 1"));
    EXPECT_EQ(FindText(both, "hold its sync button"), nullptr);
    EXPECT_EQ(FindText(LayOutPanel({}, {}, "", false), "Your controllers"), nullptr);
}

TEST(PanelLayoutTest, ShowsOnlyThatBluetoothIsOff)
{
    auto overview = WithSession(std::nullopt);
    overview.bluetoothOff = true;
    overview.problem = "Bluetooth is turned off";
    overview.search = sessions::SearchState::Off;
    const auto main = LayOutPanel(overview, {}, "Something happened", false);
    EXPECT_NE(FindText(main, "Bluetooth is turned off"), nullptr);
    EXPECT_EQ(FindText(main, "Controller 2"), nullptr);
    EXPECT_EQ(FindText(main, "Something"), nullptr);
    EXPECT_EQ(FindText(main, "Search"), nullptr);
    EXPECT_NE(FindControl(main, kSettings), nullptr);

    const auto settings = LayOutPanel(overview, kSettingsPage, "", false);
    EXPECT_NE(FindControl(settings, For(TrayAction::AskToDelete)), nullptr);
}

TEST(PanelLayoutTest, StartsAndStopsTheSearchAtTheTopRight)
{
    constexpr TrayCommand kSearch{.action = TrayAction::ToggleSearch};
    auto overview = WithSession(Connected());
    overview.search = sessions::SearchState::Off;
    const auto off = LayOutPanel(overview, {}, "", false);
    ASSERT_NE(FindControl(off, kSearch), nullptr);
    EXPECT_GT(FindControl(off, kSearch)->place.left, kPanelWidth / 2.0F);
    EXPECT_EQ(FindControl(off, kSearch)->place.top, FindText(off, "Controllers")->place.top);
    EXPECT_EQ(FindControl(off, kSearch)->part, PanelPart::RefreshButton);
    const auto moves = [](const PanelContent& content) {
        return std::ranges::contains(content.items, PanelPart::Progress, &PanelItem::part);
    };
    EXPECT_FALSE(moves(off));

    for (const auto search : {sessions::SearchState::Requested, sessions::SearchState::Automatic})
    {
        overview.search = search;
        const auto searching = LayOutPanel(overview, {}, "", false);
        ASSERT_NE(FindControl(searching, kSearch), nullptr);
        EXPECT_EQ(FindControl(searching, kSearch)->part, PanelPart::StopButton);
        EXPECT_TRUE(moves(searching));
        // The title is in the middle between the top and the line.
        const auto title = FindText(searching, "Controllers")->place;
        const auto line = std::ranges::find(searching.items, PanelPart::Progress, &PanelItem::part);
        EXPECT_EQ(title.top, line->place.top - title.bottom);
        EXPECT_EQ(FindText(searching, "Your controllers")->place,
                  FindText(off, "Your controllers")->place);
    }
}

TEST(PanelLayoutTest, MovesTheLineFromOneSideToTheOther)
{
    using namespace std::chrono_literals;
    const PanelItem line{.part = PanelPart::Progress, .place = {.left = 10.0F, .right = 110.0F}};
    EXPECT_EQ(MovingPartOf(line, 0ms).right, 10.0F);
    float last = 10.0F;
    for (auto time = 0ms; time < 1800ms; time += 15ms)
    {
        const auto [left, right] = MovingPartOf(line, time);
        EXPECT_GE(left, last);
        EXPECT_LE(left, right);
        EXPECT_LE(right, 110.0F);
        last = left;
    }
    EXPECT_GT(last, 105.0F);
    EXPECT_EQ(MovingPartOf(line, 1800ms).right, 10.0F); // Again from the start.
}

TEST(PanelLayoutTest, ListsOnlyYourControllersInTheSettings)
{
    auto overview = WithSession(Connected());
    overview.controllers.push_back({.number = 3, .address = 0x20});
    const auto content = LayOutPanel(overview, kSettingsPage, "", false);
    ASSERT_NE(FindText(content, "01:02:03:04:0A:0B"), nullptr);
    EXPECT_FALSE(FindText(content, "01:02:03:04:0A:0B")->command.has_value());
    EXPECT_NE(FindControl(content, For(TrayAction::AskToRename)), nullptr);
    EXPECT_NE(FindControl(content, For(TrayAction::AskToDelete)), nullptr);
    EXPECT_EQ(FindText(content, "Controller 3"), nullptr);
}

TEST(PanelLayoutTest, ShowsTheAddressOfANamedControllerOnlyInTheSettings)
{
    auto overview = WithSession(std::nullopt);
    overview.controllers.front().name = "Blue pad";
    EXPECT_EQ(FindText(LayOutPanel(overview, {}, "", false), "01:02"), nullptr);
    const auto settings = LayOutPanel(overview, kSettingsPage, "", false);
    ASSERT_NE(FindText(settings, "Blue pad"), nullptr);
    EXPECT_EQ(FindText(settings, "Blue pad")->addressLine, "01:02:03:04:0A:0B");
    EXPECT_EQ(FindText(settings, "Blue pad")->note, "");
}

TEST(PanelLayoutTest, AsksForANewName)
{
    auto overview = WithSession(std::nullopt);
    overview.controllers.front().name = "Blue pad";
    const auto ask = For(TrayAction::AskToRename);
    const auto asking = NextPage(kSettingsPage, ask);
    const auto content = LayOutPanel(overview, asking, "", false);
    ASSERT_NE(FindControl(content, ask), nullptr);
    EXPECT_EQ(FindControl(content, ask)->part, PanelPart::TextBox);
    EXPECT_EQ(FindControl(content, ask)->text, "Blue pad");
    EXPECT_NE(FindControl(content, For(TrayAction::Rename)), nullptr);
    EXPECT_EQ(NextPage(asking, For(TrayAction::Rename)), kSettingsPage);
    EXPECT_EQ(NextPage(asking, For(TrayAction::Cancel)), kSettingsPage);
    EXPECT_EQ(KeepPage(asking, overview), asking);
    EXPECT_EQ(KeepPage(asking, {}), kSettingsPage);
}

TEST(PanelLayoutTest, AsksBeforeDeleting)
{
    const auto overview = WithSession(std::nullopt);
    const auto before = LayOutPanel(overview, kSettingsPage, "", false);
    EXPECT_EQ(FindControl(before, For(TrayAction::Delete)), nullptr);
    const auto* const first = FindControl(before, For(TrayAction::AskToDelete));
    ASSERT_NE(first, nullptr);

    const auto asking = NextPage(kSettingsPage, For(TrayAction::AskToDelete));
    const auto after = LayOutPanel(overview, asking, "", false);
    EXPECT_NE(FindText(after, "Delete Controller 2?"), nullptr);
    ASSERT_NE(FindControl(after, For(TrayAction::Delete)), nullptr);
    // A double click must not delete it.
    EXPECT_LT(FindControl(after, For(TrayAction::Delete))->place.right, first->place.left);
    EXPECT_EQ(after.height, before.height);
    EXPECT_EQ(NextPage(asking, For(TrayAction::Cancel)), kSettingsPage);
}

TEST(PanelLayoutTest, GoesBackToWhereItCameFrom)
{
    const auto open = For(TrayAction::OpenController);
    EXPECT_EQ(NextPage({}, open), kControllerPage);
    EXPECT_EQ(NextPage(NextPage({}, open), kBack), PanelPage{});
    const auto settings = NextPage({}, kSettings);
    EXPECT_EQ(settings, kSettingsPage);
    EXPECT_EQ(NextPage(settings, kBack), PanelPage{});
    EXPECT_EQ(NextPage(kControllerPage, For(TrayAction::Toggle)), PanelPage{});
    // Its controller is gone, or no longer in use.
    EXPECT_EQ(KeepPage(kControllerPage, {}), PanelPage{});
    EXPECT_EQ(KeepPage(kControllerPage, WithSession(std::nullopt)), PanelPage{});
    EXPECT_EQ(KeepPage(kControllerPage, WithSession(Connected())), kControllerPage);
}

TEST(PanelLayoutTest, ShowsTheSettingsOfAController)
{
    auto overview = WithSession(sessions::SessionView{});
    overview.controllers.front().sound = true;
    const auto waiting = LayOutPanel(overview, kControllerPage, "", false);
    EXPECT_TRUE(FindControl(waiting, For(TrayAction::ToggleSound))->on);
    EXPECT_NE(FindText(waiting, "01:02:03:04:0A:0B"), nullptr);
    EXPECT_EQ(FindText(waiting, "Battery"), nullptr);
    EXPECT_EQ(FindControl(waiting, For(TrayAction::Toggle))->text, "Stop waiting");
    const auto connected = LayOutPanel(WithSession(Connected()), kControllerPage, "", false);
    EXPECT_FALSE(FindControl(connected, For(TrayAction::ToggleSound))->on);
    EXPECT_NE(FindText(connected, "Battery: 89%"), nullptr);
    EXPECT_EQ(FindControl(connected, For(TrayAction::Toggle))->text, "Disconnect");
}

TEST(PanelLayoutTest, ShowsTheMessageAndTheStartupChoice)
{
    constexpr TrayCommand kStartup{.action = TrayAction::ToggleStartup};
    EXPECT_FALSE(FindControl(LayOutPanel({}, kSettingsPage, "", false), kStartup)->on);
    EXPECT_TRUE(FindControl(LayOutPanel({}, kSettingsPage, "", true), kStartup)->on);
    const auto main = LayOutPanel({}, {}, "Controller 2 deleted", true);
    EXPECT_NE(FindText(main, "hold its sync button"), nullptr);
    EXPECT_NE(FindText(main, "Controller 2 deleted"), nullptr);
}

TEST(PanelLayoutTest, FindsControlsByPlace)
{
    const auto content = LayOutPanel(WithSession(std::nullopt), {}, "", false);
    const auto place = FindControl(content, kQuit)->place;
    const auto* const found = FindControl(content, place.left + 1.0F, place.top + 1.0F);
    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->command, kQuit);
    EXPECT_EQ(FindControl(content, 1.0F, 1.0F), nullptr);
    EXPECT_EQ(FindControl(content, -1.0F, -1.0F), nullptr);
}

TEST(PanelLayoutTest, MovesBetweenControlsWithTheKeyboard)
{
    const auto content = LayOutPanel(WithSession(Connected()), {}, "", false);
    constexpr TrayCommand kSearch{.action = TrayAction::ToggleSearch};
    EXPECT_EQ(NextControl(content, std::nullopt, true), kSearch);
    EXPECT_EQ(NextControl(content, std::nullopt, false), kQuit);
    EXPECT_EQ(NextControl(content, kQuit, true), kSearch);
    EXPECT_EQ(NextControl(content, kSearch, true), For(TrayAction::OpenController));
    EXPECT_EQ(NextControl(content, kSearch, false), kQuit);
    EXPECT_EQ(NextControl({}, std::nullopt, true), std::nullopt);
    // The slider stays the same control while its value changes.
    const auto page = LayOutPanel(WithSession(Connected()), kControllerPage, "", false);
    auto moved = For(TrayAction::SetVolume);
    moved.volume = 7;
    EXPECT_EQ(NextControl(page, moved, true), For(TrayAction::Toggle));
}

TEST(PanelLayoutTest, TurnsAPlaceOnTheSliderIntoAValue)
{
    const auto content = LayOutPanel(WithSession(Connected()), kControllerPage, "", false);
    const auto& slider = *FindControl(content, For(TrayAction::SetVolume));
    const auto [left, right] = RangeOf(slider);
    EXPECT_EQ(slider.value, 3U);
    EXPECT_EQ(SliderValueAt(slider, left), 0U);
    EXPECT_EQ(SliderValueAt(slider, (left + right) / 2.0F), 5U);
    EXPECT_EQ(SliderValueAt(slider, right), 10U);
    EXPECT_EQ(SliderValueAt(slider, -100.0F), 0U);
    EXPECT_EQ(SliderValueAt(slider, 1000.0F), 10U);
}

} // namespace
} // namespace switch2::tray
