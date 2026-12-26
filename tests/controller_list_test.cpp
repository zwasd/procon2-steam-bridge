#include "switch2/sessions/controller_list.h"

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/advertisement.h"
#include "switch2/sessions/saved_controllers.h"
#include "switch2/sessions/session_status.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

namespace switch2::sessions
{
namespace
{

using namespace std::chrono_literals;
using protocol::AdvertisementKind;
using protocol::ControllerModel;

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

TEST(ControllerListTest, ShowsAFoundController)
{
    ControllerList list;
    list.Add(MakeController(0x010203040A0B), kStart);
    const auto view = list.View(0, kStart);
    ASSERT_EQ(view.size(), 1U);
    EXPECT_EQ(view.front().number, 1U);
    EXPECT_EQ(view.front().address, 0x010203040A0BU);
    EXPECT_EQ(view.front().presence, Presence::Ready);
    EXPECT_FALSE(view.front().saved);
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
    EXPECT_TRUE(list.View(0, kStart).empty());
}

TEST(ControllerListTest, SaysWhenAControllerIsNoLongerNearby)
{
    ControllerList list;
    list.Add(MakeController(0x10), kStart);
    EXPECT_EQ(list.View(0, kStart + 6s).front().presence, Presence::Away);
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
    EXPECT_EQ(list.View(0x111111111111, kStart).front().presence, Presence::Ready);
    EXPECT_EQ(list.View(0x222222222222, kStart).front().presence, Presence::LooksForAnother);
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
    EXPECT_EQ(list.View(0, kStart).front().presence, Presence::Away);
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

} // namespace
} // namespace switch2::sessions
