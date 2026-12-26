#include "tray_menu.h"

#include "controller_manager.h"
#include "session_status.h"
#include "tray_picture.h"
#include "wanted_controllers.h"

#include "switch2/protocol/input_report.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

namespace switch2::emulation
{
namespace
{

using testing::ElementsAre;
using testing::HasSubstr;
using testing::IsEmpty;
using testing::Not;
using Overview = ControllerManager::Overview;

constexpr std::uint64_t kAddress = 0x010203040A0B;

Overview WithSession(std::optional<SessionView> session)
{
    return {.controllers = {{.number = 2, .address = kAddress, .session = std::move(session)}},
            .volume = 3,
            .maximumVolume = 10};
}

SessionView Connected(unsigned level = 8)
{
    return {.state = SessionState::Connected,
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
    const auto items = MakeTrayMenu(WithSession(std::nullopt));
    const auto* const controller = Find(items, "01:02:03:04:0A:0B");
    ASSERT_NE(controller, nullptr);
    EXPECT_FALSE(controller->checked);
    const auto* const connect = Find(controller->submenu, "Connect");
    ASSERT_NE(connect, nullptr);
    EXPECT_EQ(connect->command,
              (TrayCommand{.action = TrayAction::Toggle, .number = 2, .address = kAddress}));
    EXPECT_EQ(Find(controller->submenu, "sound"), nullptr);
    EXPECT_EQ(Find(items, "volume"), nullptr);
    EXPECT_NE(Find(items, "Quit"), nullptr);
}

TEST(TrayMenuTest, OffersSoundAndVolumeOnceConnected)
{
    auto session = Connected();
    session.sound = SoundState::On;
    const auto items = MakeTrayMenu(WithSession(session));
    const auto* const controller = Find(items, "connected, Battery: 89%, sound on");
    ASSERT_NE(controller, nullptr);
    EXPECT_TRUE(controller->checked);
    EXPECT_NE(Find(controller->submenu, "Disconnect"), nullptr);
    const auto* const sound = Find(controller->submenu, "sound");
    ASSERT_NE(sound, nullptr);
    EXPECT_TRUE(sound->checked);
    const auto* const volume = Find(items, "Headphone volume: 3");
    ASSERT_NE(volume, nullptr);
    ASSERT_EQ(volume->submenu.size(), 11U);
    EXPECT_TRUE(volume->submenu.at(3).checked);
    EXPECT_EQ(volume->submenu.at(7).command,
              (TrayCommand{.action = TrayAction::SetVolume, .number = 7}));
}

TEST(TrayMenuTest, OffersNothingTwiceWhileDisconnecting)
{
    auto session = Connected();
    session.stopping = true;
    const auto items = MakeTrayMenu(WithSession(session));
    const auto* const controller = Find(items, "disconnecting");
    ASSERT_NE(controller, nullptr);
    EXPECT_EQ(Find(controller->submenu, "onnect"), nullptr);
}

TEST(TrayMenuTest, ShowsProblemsWithoutACommand)
{
    auto overview = WithSession(SessionView{.problem = "it broke"});
    overview.problem = "Bluetooth is turned off";
    const auto items = MakeTrayMenu(overview);
    const auto* const problem = Find(items, "Bluetooth is turned off");
    ASSERT_NE(problem, nullptr);
    EXPECT_FALSE(problem->command.has_value());
    const auto* const controller = Find(items, "waiting");
    ASSERT_NE(controller, nullptr);
    EXPECT_NE(Find(controller->submenu, "it broke"), nullptr);
    EXPECT_NE(Find(controller->submenu, "Stop waiting"), nullptr);
}

TEST(TrayMenuTest, OffersASearchOnlyWhenItIsNotAutomatic)
{
    Overview overview;
    EXPECT_EQ(Find(MakeTrayMenu(overview), "Search"), nullptr);
    overview.search = SearchState::Off;
    auto items = MakeTrayMenu(overview);
    ASSERT_NE(Find(items, "Search"), nullptr);
    EXPECT_FALSE(Find(items, "Search")->checked);
    overview.search = SearchState::Requested;
    items = MakeTrayMenu(overview);
    EXPECT_TRUE(Find(items, "Search")->checked);
}

TEST(TrayMenuTest, ChoosesTheColour)
{
    EXPECT_EQ(ChooseTrayColour({}), TrayColour::Grey);
    EXPECT_EQ(ChooseTrayColour(WithSession(std::nullopt)), TrayColour::Grey);
    EXPECT_EQ(ChooseTrayColour(WithSession(SessionView{})), TrayColour::Amber);
    EXPECT_EQ(ChooseTrayColour(WithSession(Connected())), TrayColour::Green);
    EXPECT_EQ(ChooseTrayColour(WithSession(Connected(1))), TrayColour::Red);
    EXPECT_EQ(ChooseTrayColour({.problem = "Bluetooth is turned off"}), TrayColour::Red);
}

TEST(TrayMenuTest, DescribesOnlyControllersInUseInTheTooltip)
{
    EXPECT_THAT(MakeTooltip(WithSession(std::nullopt)), HasSubstr("No controller connected"));
    const auto text = MakeTooltip(WithSession(Connected()));
    EXPECT_THAT(text, HasSubstr("2: connected, Battery: 89%"));
    EXPECT_THAT(text, Not(HasSubstr("No controller")));
    EXPECT_THAT(MakeTooltip({.problem = "it broke"}), HasSubstr("Problem: it broke"));
}

TEST(TrayNewsTest, TellsOnceToHoldTheSyncButton)
{
    TrayNews news;
    EXPECT_THAT(news.Update(WithSession(std::nullopt)), IsEmpty());
    EXPECT_THAT(news.Update(WithSession(SessionView{})),
                ElementsAre("Controller 2: hold its sync button until the lights sweep."));
    EXPECT_THAT(news.Update(WithSession(SessionView{})), IsEmpty());
    EXPECT_THAT(news.Update(WithSession(Connected())), IsEmpty());
    EXPECT_THAT(news.Update(WithSession(SessionView{})),
                ElementsAre(HasSubstr("lost its connection")));
}

TEST(TrayNewsTest, SaysNothingWhenTheUserDisconnects)
{
    TrayNews news;
    EXPECT_THAT(news.Update(WithSession(Connected())), IsEmpty());
    EXPECT_THAT(news.Update(WithSession(SessionView{.stopping = true})), IsEmpty());
    EXPECT_THAT(news.Update(WithSession(std::nullopt)), IsEmpty());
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
} // namespace switch2::emulation
