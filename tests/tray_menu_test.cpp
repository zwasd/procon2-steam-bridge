#include "tray_menu.h"

#include "tray_picture.h"

#include "switch2/protocol/input_report.h"
#include "switch2/sessions/controller_manager.h"
#include "switch2/sessions/session_status.h"
#include "switch2/sessions/wanted_controllers.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

namespace switch2::tray
{
namespace
{

using testing::AllOf;
using testing::HasSubstr;
using testing::Not;
using Overview = sessions::ControllerManager::Overview;

constexpr std::uint64_t kAddress = 0x010203040A0B;

Overview WithSession(std::optional<sessions::SessionView> session)
{
    return {.controllers =
                {{.number = 2, .address = kAddress, .volume = 3, .session = std::move(session)}},
            .maximumVolume = 10};
}

sessions::SessionView Connected(unsigned level = 8)
{
    return {.state = sessions::SessionState::Connected,
            .attached = true,
            .power = protocol::PowerState{.level = level}};
}

// Nothing if there is no such item.
const TrayItem* Find(const std::vector<TrayItem>& items, std::string_view text)
{
    for (const auto& item : items)
    {
        if (item.text.contains(text))
        {
            return &item;
        }
    }
    return nullptr;
}

TEST(TrayMenuTest, ConnectsAControllerThatIsNotInUse)
{
    const auto items = MakeTrayMenu(WithSession(std::nullopt), false);
    const auto* const controller = Find(items, "01:02:03:04:0A:0B");
    ASSERT_NE(controller, nullptr);
    EXPECT_FALSE(controller->checked);
    const auto* const connect = Find(controller->submenu, "Connect");
    ASSERT_NE(connect, nullptr);
    EXPECT_EQ(connect->command,
              (TrayCommand{.action = TrayAction::Toggle, .number = 2, .address = kAddress}));
    // Only after a second step.
    const auto* const remove = Find(controller->submenu, "Delete");
    ASSERT_NE(remove, nullptr);
    EXPECT_FALSE(remove->command.has_value());
    ASSERT_EQ(remove->submenu.size(), 1U);
    EXPECT_EQ(remove->submenu.front().command,
              (TrayCommand{.action = TrayAction::Delete, .number = 2, .address = kAddress}));
    EXPECT_NE(Find(items, "Quit"), nullptr);
}

TEST(TrayMenuTest, OffersSoundAndVolume)
{
    auto session = Connected();
    session.sound = sessions::SoundState::On;
    const auto items = MakeTrayMenu(WithSession(session), false);
    const auto* const controller = Find(items, "connected, Battery: 89%, sound on");
    ASSERT_NE(controller, nullptr);
    EXPECT_TRUE(controller->checked);
    EXPECT_NE(Find(controller->submenu, "Disconnect"), nullptr);
    const auto* const sound = Find(controller->submenu, "sound");
    ASSERT_NE(sound, nullptr);
    EXPECT_TRUE(sound->checked);
    const auto* const volume = Find(controller->submenu, "Headphone volume");
    ASSERT_NE(volume, nullptr);
    ASSERT_EQ(volume->submenu.size(), 4U);
    EXPECT_FALSE(volume->submenu.at(0).checked);
    EXPECT_TRUE(volume->submenu.at(1).checked);
    EXPECT_FALSE(volume->submenu.at(2).checked);
    EXPECT_EQ(
        volume->submenu.at(3).command,
        (TrayCommand{
            .action = TrayAction::SetVolume, .number = 2, .address = kAddress, .volume = 10}));
}

TEST(TrayMenuTest, OffersNothingTwiceWhileDisconnecting)
{
    auto session = Connected();
    session.stopping = true;
    const auto items = MakeTrayMenu(WithSession(session), false);
    const auto* const controller = Find(items, "disconnecting");
    ASSERT_NE(controller, nullptr);
    EXPECT_EQ(Find(controller->submenu, "onnect"), nullptr);
}

TEST(TrayMenuTest, ShowsProblemsWithoutACommand)
{
    auto overview = WithSession(sessions::SessionView{.problem = "it broke"});
    overview.problem = "no adapter";
    const auto items = MakeTrayMenu(overview, false);
    const auto* const problem = Find(items, "Problem: no adapter");
    ASSERT_NE(problem, nullptr);
    EXPECT_FALSE(problem->command.has_value());
    const auto* const controller = Find(items, "waiting");
    ASSERT_NE(controller, nullptr);
    EXPECT_NE(Find(controller->submenu, "it broke"), nullptr);
    EXPECT_NE(Find(controller->submenu, "Stop waiting"), nullptr);
}

TEST(TrayMenuTest, OffersOnlySettingsWhileBluetoothIsOff)
{
    auto overview = WithSession(std::nullopt);
    overview.bluetoothOff = true;
    overview.problem = "Bluetooth is turned off";
    const auto items = MakeTrayMenu(overview, false);
    EXPECT_EQ(items.front().text, "Bluetooth is turned off");
    const auto* const settings = Find(items, "Controller settings");
    ASSERT_NE(settings, nullptr);
    ASSERT_EQ(settings->submenu.size(), 1U);
    EXPECT_EQ(Find(settings->submenu.front().submenu, "Connect"), nullptr);
    EXPECT_NE(Find(settings->submenu.front().submenu, "Delete"), nullptr);
    EXPECT_EQ(ChooseTrayColour(overview), TrayColour::Grey);
    EXPECT_THAT(MakeTooltip(overview),
                AllOf(HasSubstr("Bluetooth is turned off"), Not(HasSubstr("Problem"))));
}

TEST(TrayMenuTest, StartsAndStopsTheSearch)
{
    Overview overview;
    ASSERT_NE(Find(MakeTrayMenu(overview, false), "Search"), nullptr);
    EXPECT_TRUE(Find(MakeTrayMenu(overview, false), "Search")->checked);
    overview.search = sessions::SearchState::Off;
    auto items = MakeTrayMenu(overview, false);
    ASSERT_NE(Find(items, "Search"), nullptr);
    EXPECT_FALSE(Find(items, "Search")->checked);
    overview.search = sessions::SearchState::Requested;
    items = MakeTrayMenu(overview, true);
    EXPECT_TRUE(Find(items, "Search")->checked);
    EXPECT_TRUE(Find(items, "Start with Windows")->checked);
}

TEST(TrayMenuTest, ChoosesTheColour)
{
    EXPECT_EQ(ChooseTrayColour({}), TrayColour::Grey);
    EXPECT_EQ(ChooseTrayColour(WithSession(std::nullopt)), TrayColour::Grey);
    EXPECT_EQ(ChooseTrayColour(WithSession(sessions::SessionView{})), TrayColour::Amber);
    EXPECT_EQ(ChooseTrayColour(WithSession(Connected())), TrayColour::Green);
    EXPECT_EQ(ChooseTrayColour(WithSession(Connected(1))), TrayColour::Red);
    EXPECT_EQ(ChooseTrayColour({.problem = "no adapter"}), TrayColour::Red);
}

TEST(TrayMenuTest, DescribesOnlyControllersInUseInTheTooltip)
{
    EXPECT_THAT(MakeTooltip(WithSession(std::nullopt)), HasSubstr("No controller connected"));
    const auto text = MakeTooltip(WithSession(Connected()));
    EXPECT_THAT(text, HasSubstr("2: connected, Battery: 89%"));
    EXPECT_THAT(text, Not(HasSubstr("No controller")));
    EXPECT_THAT(MakeTooltip({.problem = "it broke"}), HasSubstr("Problem: it broke"));
}

TEST(TrayPictureTest, DrawsAColouredShapeOnATransparentBackground)
{
    for (const unsigned size : {16U, 20U, 32U})
    {
        const auto pixels = DrawTrayPicture(TrayColour::Green, size);
        ASSERT_EQ(pixels.size(), size * size);
        EXPECT_EQ(pixels.front() >> 24U, 0U);
        EXPECT_EQ(pixels.at((size * size / 2) + (size / 2)), 0xFF28AA46U);
    }
}

} // namespace
} // namespace switch2::tray
