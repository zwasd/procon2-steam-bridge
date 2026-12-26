#include "controller_list.h"

#include "saved_controllers.h"
#include "session_status.h"
#include "wanted_controllers.h"

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/advertisement.h"
#include "switch2/protocol/input_report.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

namespace switch2::emulation
{
namespace
{

using namespace std::chrono_literals;
using protocol::AdvertisementKind;
using protocol::ControllerModel;
using testing::HasSubstr;
using testing::Not;

using Saved = std::vector<SavedController>;

constexpr ControllerList::Clock::time_point kStart{100s};

bluetooth::DiscoveredController MakeController(
    std::uint64_t address, ControllerModel model = ControllerModel::ProController2)
{
    bluetooth::DiscoveredController controller;
    controller.address = address;
    controller.advertisement.kind = AdvertisementKind::Standard;
    controller.advertisement.model = model;
    return controller;
}

TEST(ControllerListTest, ShowsTheFullAddressAndThatItIsReady)
{
    ControllerList list;
    list.Add(MakeController(0x010203040A0B), kStart);
    const auto text = list.Format({}, kStart);
    EXPECT_THAT(text, HasSubstr("01:02:03:04:0A:0B  ready"));
    EXPECT_THAT(text, Not(HasSubstr("(saved)")));
}

TEST(ControllerListTest, FindsAddressesByNumber)
{
    ControllerList list;
    list.Add(MakeController(0x10), kStart);
    list.Add(MakeController(0x20), kStart);
    list.Add(MakeController(0x10), kStart + 1s); // Seen again: keeps its number.
    EXPECT_EQ(list.AddressOf(1), 0x10U);
    EXPECT_EQ(list.AddressOf(2), 0x20U);
    for (const unsigned number : {0U, 3U, 9U, 10U})
    {
        EXPECT_EQ(list.AddressOf(number), std::nullopt);
    }
}

TEST(ControllerListTest, NamesControllers)
{
    ControllerList list(std::array{SavedController{.number = 1, .address = 0x10}});
    list.Add(MakeController(0x20), kStart);
    EXPECT_EQ(list.NameOf(1), "Controller 1");
    EXPECT_EQ(list.SetName(1, " Controller 1 "), RenameResult::Unchanged); // As without a name.
    EXPECT_EQ(list.SetName(1, " Blue pad\n"), RenameResult::Changed);
    EXPECT_EQ(list.SetName(1, "Blue pad"), RenameResult::Unchanged);
    EXPECT_EQ(list.NameOf(1), "Blue pad");
    EXPECT_EQ(list.Saved().front().name, "Blue pad");
    EXPECT_THAT(list.Format({.selected = 1}, kStart), HasSubstr("\nBlue pad\n"));
    const auto view = list.View(0, kStart);
    EXPECT_EQ(DisplayName(view.front()), "Blue pad");
    EXPECT_TRUE(view.front().saved);
    EXPECT_FALSE(view.back().saved);
    EXPECT_EQ(list.SetName(1, ""), RenameResult::Changed);
    EXPECT_EQ(list.NameOf(1), "Controller 1");
    EXPECT_EQ(list.SetName(3, "Nobody"), RenameResult::Unchanged);
}

TEST(ControllerListTest, RefusesNamesThatAreTaken)
{
    ControllerList list(std::array{SavedController{.number = 1, .address = 0x10, .name = "Pad"},
                                   SavedController{.number = 2, .address = 0x20}});
    EXPECT_EQ(list.SetName(2, " pad"), RenameResult::Taken);
    EXPECT_EQ(list.SetName(2, "controller 1"), RenameResult::Taken);
    EXPECT_EQ(list.SetName(2, "Controller 9"), RenameResult::Taken); // It may come later.
    EXPECT_EQ(list.NameOf(2), "Controller 2");
    EXPECT_EQ(list.SetName(1, "PAD"), RenameResult::Changed); // Its own.
    EXPECT_FALSE(list.Delete(3));
    EXPECT_TRUE(list.Delete(1));
    EXPECT_EQ(list.SetName(2, "Pad"), RenameResult::Changed);
}

TEST(ControllerListTest, IgnoresOtherModels)
{
    ControllerList list;
    list.Add(MakeController(0x10, ControllerModel::JoyCon2Left), kStart);
    list.Add(MakeController(0x20, ControllerModel::Unknown), kStart);
    EXPECT_EQ(list.AddressOf(1), std::nullopt);
    EXPECT_THAT(list.Format({}, kStart), HasSubstr("Looking for controllers"));
}

TEST(ControllerListTest, SaysWhenAControllerIsNoLongerNearby)
{
    ControllerList list;
    list.Add(MakeController(0x10), kStart);
    EXPECT_THAT(list.Format({}, kStart + 6s), HasSubstr("not nearby"));
    // It can still be picked: the program then waits for it.
    EXPECT_EQ(list.AddressOf(1), 0x10U);
}

TEST(ControllerListTest, SaysWhichHostAControllerLooksFor)
{
    auto controller = MakeController(0x10);
    controller.advertisement.kind = AdvertisementKind::Reconnection;
    controller.advertisement.hostAddress.fill(std::byte{0x11});
    ControllerList list;
    list.Add(controller, kStart);
    EXPECT_THAT(list.Format({.ownAddress = 0x111111111111}, kStart), HasSubstr("  ready"));
    EXPECT_THAT(list.Format({.ownAddress = 0x222222222222}, kStart),
                HasSubstr("looking for another"));
}

TEST(ControllerListTest, ReusesOnlyNumbersThatAreLongUnused)
{
    ControllerList list(std::array{SavedController{.number = 1, .address = 1}});
    for (std::uint64_t address = 2; address <= kMaximumControllers; ++address)
    {
        list.Add(MakeController(address), kStart + (address <= 3 ? 0s : 30s));
    }
    list.SetSession(2, SessionView{});
    list.Add(MakeController(0x50), kStart + 60s);
    EXPECT_THAT(list.Format({}, kStart), HasSubstr("The list is full"));
    EXPECT_EQ(list.AddressOf(3), 3U);
    list.Add(MakeController(0x50), kStart + 61s);
    EXPECT_EQ(list.AddressOf(1), 1U); // Saved.
    EXPECT_EQ(list.AddressOf(2), 2U); // In use.
    EXPECT_EQ(list.AddressOf(3), 0x50U);
}

TEST(ControllerListTest, KeepsSavedControllersAndTheirNumbers)
{
    const Saved saved{{.number = 2, .address = 0x20}};
    ControllerList list(saved);
    EXPECT_THAT(list.Format({}, kStart), HasSubstr("not nearby"));
    list.Add(MakeController(0x30), kStart);
    list.Add(MakeController(0x20), kStart);
    EXPECT_EQ(list.AddressOf(1), 0x30U);
    EXPECT_EQ(list.AddressOf(2), 0x20U);
    EXPECT_EQ(list.Saved(), saved);

    EXPECT_TRUE(list.Save(1));
    EXPECT_FALSE(list.Save(1)); // Already saved.
    EXPECT_FALSE(list.Save(5)); // Nothing there.
    EXPECT_EQ(list.Saved(),
              (Saved{{.number = 1, .address = 0x30}, {.number = 2, .address = 0x20}}));
}

TEST(ControllerListTest, RemembersSoundForEachController)
{
    const Saved saved{{.number = 1, .address = 0x10},
                      {.number = 2, .address = 0x20, .sound = true}};
    ControllerList list(saved);
    EXPECT_FALSE(list.WantsSound(1));
    EXPECT_TRUE(list.WantsSound(2));
    EXPECT_FALSE(list.WantsSound(0));
    EXPECT_FALSE(list.WantsSound(3));
    EXPECT_EQ(list.Saved(), saved);

    EXPECT_TRUE(list.SetSound(1, true));
    EXPECT_FALSE(list.SetSound(1, true)); // Nothing new to save.
    EXPECT_FALSE(list.SetSound(3, true)); // Nothing there.
    EXPECT_TRUE(list.WantsSound(1));

    list.Delete(2);
    list.Add(MakeController(0x20), kStart);
    EXPECT_FALSE(list.WantsSound(2));
    EXPECT_FALSE(list.SetSound(2, true)); // Not saved yet, so there is nothing to store.
    EXPECT_TRUE(list.Save(2));
    EXPECT_TRUE(list.Saved().at(1).sound);
}

TEST(ControllerListTest, RemembersTheVolumeForEachController)
{
    ControllerList list(
        Saved{{.number = 1, .address = 0x10, .volume = 7}, {.number = 2, .address = 0x20}});
    list.SetFirstVolume(4);
    EXPECT_EQ(list.VolumeOf(1), 7U);
    EXPECT_EQ(list.VolumeOf(2), 4U);
    EXPECT_EQ(list.VolumeOf(9), 4U);
    EXPECT_TRUE(list.SetVolume(2, 5));
    EXPECT_FALSE(list.SetVolume(2, 5)); // Nothing new to save.
    EXPECT_FALSE(list.SetVolume(3, 5)); // Nothing there.
    EXPECT_EQ(list.VolumeOf(1), 7U);
    EXPECT_EQ(list.Saved().at(1).volume, 5U);
}

TEST(ControllerListTest, DeletesAControllerOnceItIsNotInUse)
{
    ControllerList list(Saved{{.number = 1, .address = 0x10}, {.number = 2, .address = 0x20}});
    EXPECT_TRUE(list.Delete(1));
    EXPECT_EQ(list.AddressOf(1), std::nullopt);
    EXPECT_FALSE(list.Delete(1));

    list.SetSession(2, SessionView{.state = SessionState::Connected});
    EXPECT_TRUE(list.Delete(2));
    EXPECT_EQ(list.Saved(), Saved{});
    EXPECT_EQ(list.AddressOf(2), 0x20U); // Its number stays taken while it disconnects.
    EXPECT_FALSE(list.Save(2));          // Being connected must not save it again.
    list.SetSession(2, std::nullopt);
    EXPECT_EQ(list.AddressOf(2), std::nullopt);
}

TEST(ControllerListTest, ShowsWhatEachSessionDoes)
{
    ControllerList list(Saved{{.number = 1, .address = 0x10}});
    const auto shown = [&list](const SessionView& view, std::chrono::milliseconds later = 0ms) {
        list.SetSession(1, view);
        return list.Format({}, kStart + later);
    };
    const SessionView waiting;
    EXPECT_THAT(shown(waiting), HasSubstr("WAITING: hold its sync button"));
    EXPECT_NE(shown(waiting), shown(waiting, 150ms)); // The mark moves.
    EXPECT_THAT(shown({.state = SessionState::Connecting}), HasSubstr("connecting"));
    const SessionView connected{.state = SessionState::Connected, .attached = true};
    EXPECT_THAT(shown(connected), HasSubstr("CONNECTED\x1b"));
    EXPECT_EQ(shown(connected), shown(connected, 150ms));
    EXPECT_THAT(shown({.state = SessionState::Connected}), HasSubstr("not in Steam yet"));
    EXPECT_THAT(shown({.attached = true}), HasSubstr("CONNECTION LOST"));
    EXPECT_THAT(shown({.stopping = true}), HasSubstr("disconnecting"));
    EXPECT_THAT(shown({.problem = "it broke"}), HasSubstr("it broke"));
}

TEST(ControllerListTest, ShowsProblemsMessagesAndTheKeys)
{
    const ControllerList empty;
    EXPECT_THAT(empty.Format({.problem = "Bluetooth is turned off"}, kStart),
                HasSubstr("Problem: Bluetooth is turned off"));
    EXPECT_THAT(empty.Format({}, kStart), Not(HasSubstr("Problem")));
    EXPECT_THAT(empty.Format({}, kStart), Not(HasSubstr("D: delete")));

    const ControllerList list(Saved{{.number = 1, .address = 0x10}});
    EXPECT_THAT(list.Format({.message = "Controller 2 deleted"}, kStart),
                HasSubstr("Controller 2 deleted."));
    EXPECT_THAT(list.Format({.selected = 1}, kStart), HasSubstr("D: delete"));
    EXPECT_THAT(list.Format({.selected = 1, .asksToDelete = true}, kStart),
                AllOf(HasSubstr("Delete controller 1 from the list?"), Not(HasSubstr("D: "))));
}

TEST(ControllerListTest, ShowsInformationAboutTheSelectedController)
{
    ControllerList list(Saved{{.number = 1, .address = 0x10}});
    EXPECT_THAT(list.Format({}, kStart), Not(HasSubstr("Address")));
    EXPECT_THAT(list.Format({.selected = 2}, kStart), Not(HasSubstr("Address")));
    EXPECT_THAT(list.Format({.selected = 1}, kStart), HasSubstr("Connect it to see"));

    list.SetSession(1, SessionView{.state = SessionState::Connected,
                                   .attached = true,
                                   .firmware = "2.1.4",
                                   .batteryMillivolts = 3925,
                                   .power = protocol::PowerState{.level = 8},
                                   .reportsPerSecond = 120,
                                   .longestGap = 15250us,
                                   .averageDelay = 125us});
    const auto text = list.Format({.selected = 1}, kStart);
    EXPECT_THAT(text, HasSubstr("Firmware    2.1.4"));
    EXPECT_THAT(text, HasSubstr("Battery     89%\n"));
    EXPECT_THAT(text, HasSubstr("Voltage     3.9"));
    EXPECT_THAT(text, HasSubstr("120 reports per second"));
    EXPECT_THAT(text, HasSubstr("Longest gap 15."));
    EXPECT_THAT(text, HasSubstr("App delay   0.1"));
}

TEST(ControllerListTest, ShowsTheBatteryNextToAConnectedController)
{
    ControllerList list(Saved{{.number = 1, .address = 0x10}});
    const auto shown = [&list](SessionState state, protocol::PowerState power) {
        list.SetSession(1, SessionView{.state = state, .attached = true, .power = power});
        return list.Format({}, kStart);
    };
    constexpr auto kConnected = SessionState::Connected;
    EXPECT_THAT(shown(kConnected, {.level = 9}), HasSubstr("Battery: 100%"));
    EXPECT_THAT(shown(kConnected, {.level = 0}),
                AllOf(HasSubstr("\x1b[91mBattery: 0%"), HasSubstr("Battery low")));
    EXPECT_THAT(shown(kConnected, {.level = 1, .charging = true}),
                AllOf(HasSubstr("\x1b[0mBattery: 11%"), Not(HasSubstr("Battery low"))));
    EXPECT_THAT(shown(SessionState::Waiting, {.level = 0}), Not(HasSubstr("Battery")));
}

TEST(ControllerListTest, ShowsHeadphoneSoundOnlyWhileConnected)
{
    ControllerList list(Saved{{.number = 1, .address = 0x10, .volume = 4}});
    const auto shown = [&list](SessionState state, SoundState sound) {
        list.SetSession(1, SessionView{.state = state, .sound = sound});
        return list.Format({.selected = 1, .maximumVolume = 10}, kStart);
    };
    constexpr auto kConnected = SessionState::Connected;
    EXPECT_THAT(shown(kConnected, SoundState::Off),
                AllOf(HasSubstr("[####------]"), Not(HasSubstr("headphone sound on"))));
    EXPECT_THAT(shown(kConnected, SoundState::On), HasSubstr("headphone sound on"));
    EXPECT_THAT(shown(kConnected, SoundState::NeedsHeadphones), HasSubstr("plug in wired"));
    EXPECT_THAT(shown(SessionState::Waiting, SoundState::On), Not(HasSubstr("headphone sound on")));
}

TEST(ControllerListTest, MovesTheSelectionPastUnusedNumbers)
{
    const std::vector<ControllerView> view{{.number = 2}, {.number = 5}, {.number = 6}};
    EXPECT_EQ(MoveSelection(view, 2, true), 5U);
    EXPECT_EQ(MoveSelection(view, 6, true), 2U);
    EXPECT_EQ(MoveSelection(view, 6, false), 5U);
    EXPECT_EQ(MoveSelection(view, 2, false), 6U);
    EXPECT_EQ(MoveSelection({}, 2, true), 0U);
    EXPECT_EQ(MoveSelection({}, 2, false), 0U);
}

TEST(ControllerListTest, KeepsTheSelectionOrTakesTheNearest)
{
    const std::vector<ControllerView> view{{.number = 2}, {.number = 5}};
    EXPECT_EQ(KeepSelection(view, 0), 2U);
    EXPECT_EQ(KeepSelection(view, 5), 5U);
    EXPECT_EQ(KeepSelection(view, 3), 5U);
    EXPECT_EQ(KeepSelection(view, 9), 5U);
    EXPECT_EQ(KeepSelection({}, 5), 0U);
}

TEST(ControllerListTest, MarksOnlyTheSelectedController)
{
    const ControllerList list(
        Saved{{.number = 1, .address = 0x10}, {.number = 2, .address = 0x20}});
    const auto text = list.Format({.selected = 2}, kStart);
    EXPECT_THAT(text, HasSubstr("> Controller 2"));
    EXPECT_THAT(text, HasSubstr("  Controller 1"));
    EXPECT_THAT(text, Not(HasSubstr("> Controller 1")));
    EXPECT_THAT(list.Format({}, kStart), Not(HasSubstr(">")));
}

TEST(ControllerListTest, SaysWhetherItSearches)
{
    const ControllerList list(Saved{{.number = 1, .address = 0x10}});
    EXPECT_THAT(list.Format({}, kStart), HasSubstr("S: stop searching"));

    const auto off = list.Format({.selected = 1, .search = SearchState::Off}, kStart);
    EXPECT_THAT(off, HasSubstr("press S"));
    EXPECT_THAT(off, HasSubstr("S: search"));
    EXPECT_THAT(off, HasSubstr("not connected"));
    EXPECT_THAT(off, Not(HasSubstr("not nearby")));

    const auto requested = list.Format({.selected = 1, .search = SearchState::Requested}, kStart);
    EXPECT_THAT(requested, HasSubstr("Searching for more"));
    EXPECT_THAT(requested, HasSubstr("S: stop searching"));
}

} // namespace
} // namespace switch2::emulation
