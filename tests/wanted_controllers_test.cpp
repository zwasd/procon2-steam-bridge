#include "switch2/sessions/wanted_controllers.h"

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/advertisement.h"

#include <chrono>
#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

namespace switch2::sessions
{
namespace
{

constexpr WantedControllers::Clock::time_point kStart{std::chrono::seconds{10}};

bluetooth::DiscoveredController MakeController(std::uint64_t address)
{
    bluetooth::DiscoveredController controller;
    controller.address = address;
    controller.advertisement.model = protocol::ControllerModel::ProController2;
    return controller;
}

TEST(WantedControllersTest, GivesEachSessionOnlyItsOwnController)
{
    WantedControllers wanted;
    EXPECT_FALSE(wanted.Report(MakeController(0x10))); // Nobody waits yet.
    EXPECT_FALSE(wanted.Find(0x10).has_value());
    EXPECT_FALSE(wanted.Find(0x20).has_value());
    EXPECT_FALSE(wanted.Report(MakeController(0x30)));

    EXPECT_TRUE(wanted.Report(MakeController(0x10)));
    ASSERT_TRUE(wanted.Find(0x10).has_value());
    EXPECT_EQ(wanted.Find(0x10)->address, 0x10U);
    EXPECT_FALSE(wanted.Find(0x20).has_value());
}

TEST(WantedControllersTest, PausesTheScanWhileOneConnects)
{
    WantedControllers wanted;
    EXPECT_FALSE(wanted.Find(0x10).has_value());
    EXPECT_TRUE(wanted.NeedsScan(kStart));
    EXPECT_TRUE(wanted.Report(MakeController(0x10)));
    EXPECT_FALSE(wanted.NeedsScan(kStart));
    EXPECT_FALSE(wanted.Report(MakeController(0x10))); // Only once for each attempt.

    wanted.Release(0x10);
    EXPECT_TRUE(wanted.NeedsScan(kStart));
    EXPECT_FALSE(wanted.Find(0x10).has_value()); // The next attempt needs a new sighting.
}

TEST(WantedControllersTest, SearchesInTheBackgroundOnlyWhenAsked)
{
    WantedControllers wanted;
    wanted.SetWatched(false);
    EXPECT_FALSE(wanted.NeedsScan(kStart));
    wanted.ToggleSearch(kStart);
    EXPECT_EQ(wanted.Search(kStart), SearchState::Requested);
    wanted.ToggleSearch(kStart);
    EXPECT_FALSE(wanted.NeedsScan(kStart));

    EXPECT_FALSE(wanted.Find(0x10).has_value()); // A session waits for it.
    EXPECT_TRUE(wanted.NeedsScan(kStart));
    wanted.Release(0x10);
    EXPECT_FALSE(wanted.NeedsScan(kStart));
    wanted.SetWatched(true);
    EXPECT_EQ(wanted.Search(kStart), SearchState::Automatic);
}

TEST(WantedControllersTest, EndsARequestedSearchWhenNobodyWatches)
{
    WantedControllers wanted;
    wanted.SetConnected(0x10);
    wanted.ToggleSearch(kStart);
    EXPECT_TRUE(wanted.NeedsScan(kStart));
    wanted.SetWatched(false);
    EXPECT_FALSE(wanted.NeedsScan(kStart));
    wanted.SetWatched(true);
    EXPECT_EQ(wanted.Search(kStart), SearchState::Off);
}

TEST(WantedControllersTest, StopsSearchingOnceAControllerIsConnected)
{
    WantedControllers wanted;
    EXPECT_EQ(wanted.Search(kStart), SearchState::Automatic);
    wanted.SetConnected(0x10);
    EXPECT_EQ(wanted.Search(kStart), SearchState::Off);
    EXPECT_FALSE(wanted.NeedsScan(kStart));

    // Another one was picked, or lost its connection.
    EXPECT_FALSE(wanted.Find(0x20).has_value());
    EXPECT_TRUE(wanted.NeedsScan(kStart));
    wanted.Release(0x20);
    EXPECT_FALSE(wanted.NeedsScan(kStart));

    wanted.Release(0x10);
    EXPECT_EQ(wanted.Search(kStart), SearchState::Automatic);
}

TEST(WantedControllersTest, StopsTheAutomaticSearch)
{
    WantedControllers wanted;
    wanted.ToggleSearch(kStart);
    EXPECT_EQ(wanted.Search(kStart), SearchState::Off);
    EXPECT_FALSE(wanted.NeedsScan(kStart));
    wanted.ToggleSearch(kStart);
    EXPECT_EQ(wanted.Search(kStart), SearchState::Automatic);

    // A session that waits still needs the scan, but not once it connects or ends.
    wanted.ToggleSearch(kStart);
    EXPECT_FALSE(wanted.Find(0x10).has_value());
    EXPECT_TRUE(wanted.NeedsScan(kStart));
    EXPECT_TRUE(wanted.Report(MakeController(0x10)));
    EXPECT_EQ(wanted.Search(kStart), SearchState::Off);
    wanted.Release(0x10);
    EXPECT_FALSE(wanted.NeedsScan(kStart));

    wanted.SetWatched(false); // Only until the list is closed.
    wanted.SetWatched(true);
    EXPECT_EQ(wanted.Search(kStart), SearchState::Automatic);
}

TEST(WantedControllersTest, SearchesForMoreOnlyWhenAsked)
{
    WantedControllers wanted;
    wanted.SetConnected(0x10);
    wanted.ToggleSearch(kStart);
    EXPECT_EQ(wanted.Search(kStart), SearchState::Requested);
    EXPECT_TRUE(wanted.NeedsScan(kStart));
    wanted.ToggleSearch(kStart);
    EXPECT_EQ(wanted.Search(kStart), SearchState::Off);

    wanted.ToggleSearch(kStart);
    EXPECT_EQ(wanted.Search(kStart + WantedControllers::kSearchTime), SearchState::Off);
    wanted.SetConnected(0x20); // It found what the user wanted.
    EXPECT_EQ(wanted.Search(kStart), SearchState::Off);
}

TEST(WantedControllersTest, WaitsUntilTheControllerIsReady)
{
    WantedControllers wanted;
    wanted.SetOwnAddress(0x111111111111);
    EXPECT_FALSE(wanted.Find(0x10).has_value());

    auto controller = MakeController(0x10);
    controller.advertisement.kind = protocol::AdvertisementKind::Reconnection;
    controller.advertisement.hostAddress.fill(std::byte{0x22});
    EXPECT_FALSE(wanted.Report(controller));
    controller.advertisement.hostAddress.fill(std::byte{0x11});
    EXPECT_TRUE(wanted.Report(controller));
}

} // namespace
} // namespace switch2::sessions
