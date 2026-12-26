#include "panel_layout.h"

#include "controller_manager.h"
#include "session_status.h"
#include "tray_menu.h"
#include "wanted_controllers.h"

#include "switch2/protocol/input_report.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include <gtest/gtest.h>

namespace switch2::emulation
{
namespace
{

using Overview = ControllerManager::Overview;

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

Overview WithSession(std::optional<SessionView> session)
{
    return {.controllers =
                {{.number = 2, .address = kAddress, .volume = 3, .session = std::move(session)}},
            .maximumVolume = 10};
}

SessionView Connected(unsigned level = 8)
{
    return {.state = SessionState::Connected,
            .attached = true,
            .power = protocol::PowerState{.level = level}};
}

// Null if no item contains this text.
const PanelItem* FindText(const PanelContent& content, std::string_view text)
{
    for (const auto& item : content.items)
    {
        if (item.text.contains(text) || item.detail.contains(text))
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
    session.sound = SoundState::NeedsHeadphones;
    session.problem = "it broke";
    session.firmware = "2.1.4";
    auto overview = WithSession(session);
    overview.controllers.push_back({.number = 3, .address = 0x20});
    overview.problem = "no adapter";
    overview.search = SearchState::Off;
    auto asking = kControllerPage;
    asking.asksToDelete = true;
    for (const auto& page : {PanelPage{}, kSettingsPage, kControllerPage, asking})
    {
        ExpectInsideAndApart(LayOutPanel(overview, page, "Something happened", true));
    }
}

TEST(PanelLayoutTest, ConnectsFromTheRowOfAController)
{
    const auto toggle = For(TrayAction::Toggle);
    const auto idle = LayOutPanel(WithSession(std::nullopt), {}, "", false);
    ASSERT_NE(FindControl(idle, toggle), nullptr);
    EXPECT_EQ(FindControl(idle, toggle)->detail, "Not connected");
    EXPECT_NE(FindControl(idle, For(TrayAction::OpenController)), nullptr);
    EXPECT_EQ(FindControl(idle, For(TrayAction::SetVolume)), nullptr);

    const auto waiting = LayOutPanel(WithSession(SessionView{}), {}, "", false);
    EXPECT_NE(FindText(waiting, "Hold its sync button"), nullptr);

    const auto connected = LayOutPanel(WithSession(Connected()), {}, "", false);
    EXPECT_EQ(FindControl(connected, toggle)->detail, "Connected, battery 89%");
    EXPECT_FALSE(FindControl(connected, toggle)->on);
    const auto low = LayOutPanel(WithSession(Connected(1)), {}, "", false);
    EXPECT_TRUE(FindControl(low, toggle)->on);

    auto stopping = Connected();
    stopping.stopping = true;
    EXPECT_EQ(FindControl(LayOutPanel(WithSession(stopping), {}, "", false), toggle), nullptr);
}

TEST(PanelLayoutTest, ShowsOnlyThatBluetoothIsOff)
{
    auto overview = WithSession(std::nullopt);
    overview.bluetoothOff = true;
    overview.problem = "Bluetooth is turned off";
    overview.search = SearchState::Off;
    const auto main = LayOutPanel(overview, {}, "Something happened", false);
    EXPECT_NE(FindText(main, "Bluetooth is turned off"), nullptr);
    EXPECT_EQ(FindText(main, "Controller 2"), nullptr);
    EXPECT_EQ(FindText(main, "Something"), nullptr);
    EXPECT_EQ(FindText(main, "Search"), nullptr);
    EXPECT_NE(FindControl(main, kSettings), nullptr);

    const auto settings = LayOutPanel(overview, kSettingsPage, "", false);
    EXPECT_NE(FindControl(settings, For(TrayAction::OpenController)), nullptr);
    const auto controller = LayOutPanel(overview, kControllerPage, "", false);
    EXPECT_NE(FindControl(controller, For(TrayAction::AskToDelete)), nullptr);
}

TEST(PanelLayoutTest, HasARefreshButtonAtTheTopRight)
{
    constexpr TrayCommand kSearch{.action = TrayAction::ToggleSearch};
    auto overview = WithSession(Connected());
    overview.search = SearchState::Off;
    const auto off = LayOutPanel(overview, {}, "", false);
    ASSERT_NE(FindControl(off, kSearch), nullptr);
    EXPECT_GT(FindControl(off, kSearch)->place.left, kPanelWidth / 2.0F);
    EXPECT_EQ(FindControl(off, kSearch)->place.top, FindText(off, "Controllers")->place.top);
    EXPECT_EQ(FindText(off, "Searching"), nullptr);

    overview.search = SearchState::Requested;
    const auto requested = LayOutPanel(overview, {}, "", false);
    EXPECT_NE(FindControl(requested, kSearch), nullptr);
    EXPECT_NE(FindText(requested, "Searching"), nullptr);

    overview.search = SearchState::Automatic;
    const auto automatic = LayOutPanel(overview, {}, "", false);
    EXPECT_EQ(FindControl(automatic, kSearch), nullptr);
    EXPECT_NE(FindText(automatic, "Searching"), nullptr);
}

TEST(PanelLayoutTest, AsksBeforeDeleting)
{
    const auto overview = WithSession(std::nullopt);
    const auto before = LayOutPanel(overview, kControllerPage, "", false);
    EXPECT_EQ(FindControl(before, For(TrayAction::Delete)), nullptr);
    const auto* const first = FindControl(before, For(TrayAction::AskToDelete));
    ASSERT_NE(first, nullptr);

    const auto asking = NextPage(kControllerPage, For(TrayAction::AskToDelete));
    const auto after = LayOutPanel(overview, asking, "", false);
    ASSERT_NE(FindControl(after, For(TrayAction::Delete)), nullptr);
    // A double click must not delete it.
    EXPECT_EQ(FindControl(after, For(TrayAction::CancelDelete))->place, first->place);
    EXPECT_EQ(after.height, before.height);
    EXPECT_EQ(NextPage(asking, For(TrayAction::CancelDelete)), kControllerPage);
}

TEST(PanelLayoutTest, GoesBackToWhereItCameFrom)
{
    const auto open = For(TrayAction::OpenController);
    EXPECT_EQ(NextPage({}, open), kControllerPage);
    EXPECT_EQ(NextPage(NextPage({}, open), kBack), PanelPage{});
    const auto settings = NextPage({}, kSettings);
    EXPECT_EQ(settings, kSettingsPage);
    EXPECT_EQ(NextPage(settings, kBack), PanelPage{});
    EXPECT_EQ(NextPage(NextPage(settings, open), kBack), kSettingsPage);
    // Its controller is gone.
    EXPECT_EQ(KeepPage(NextPage(settings, open), {}), kSettingsPage);
    EXPECT_EQ(KeepPage(kControllerPage, {}), PanelPage{});
    EXPECT_EQ(KeepPage(kControllerPage, WithSession(std::nullopt)), kControllerPage);
}

TEST(PanelLayoutTest, ShowsTheSettingsOfAController)
{
    auto overview = WithSession(std::nullopt);
    overview.controllers.front().sound = true;
    const auto idle = LayOutPanel(overview, kControllerPage, "", false);
    EXPECT_TRUE(FindControl(idle, For(TrayAction::ToggleSound))->on);
    EXPECT_NE(FindText(idle, "01:02:03:04:0A:0B"), nullptr);
    EXPECT_EQ(FindText(idle, "Battery"), nullptr);
    const auto connected = LayOutPanel(WithSession(Connected()), kControllerPage, "", false);
    EXPECT_FALSE(FindControl(connected, For(TrayAction::ToggleSound))->on);
    EXPECT_NE(FindText(connected, "Battery: 89%"), nullptr);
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
    const auto toggle = For(TrayAction::Toggle);
    EXPECT_EQ(NextControl(content, std::nullopt, true), toggle);
    EXPECT_EQ(NextControl(content, std::nullopt, false), kQuit);
    EXPECT_EQ(NextControl(content, kQuit, true), toggle);
    EXPECT_EQ(NextControl(content, toggle, false), kQuit);
    EXPECT_EQ(NextControl({}, std::nullopt, true), std::nullopt);
    // The slider stays the same control while its value changes.
    const auto page = LayOutPanel(WithSession(Connected()), kControllerPage, "", false);
    auto moved = For(TrayAction::SetVolume);
    moved.volume = 7;
    EXPECT_EQ(NextControl(page, moved, true), For(TrayAction::AskToDelete));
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
} // namespace switch2::emulation
