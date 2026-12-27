#include "switch2/sessions/wanted_controllers.h"

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/advertisement.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stop_token>
#include <thread>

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

// Whether this becomes true, now or once another thread has done its part.
template <typename Condition> bool Eventually(const Condition& condition)
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds{10};
    while (!condition())
    {
        if (std::chrono::steady_clock::now() > end)
        {
            return false;
        }
        std::this_thread::yield();
    }
    return true;
}

bool EventuallyNeedsScan(const WantedControllers& wanted)
{
    return Eventually([&] { return wanted.NeedsScan(kStart); });
}

bool EventuallyReported(WantedControllers& wanted, std::uint64_t address)
{
    return Eventually([&] { return wanted.Report(MakeController(address)); });
}

// Waits for its controller on a thread of its own. Stops waiting when destroyed.
class Session
{
  public:
    Session(WantedControllers& wanted, std::uint64_t address)
        : thread_([this, &wanted, address](const std::stop_token& stopToken) {
              found_ = wanted.WaitFor(address, stopToken);
          })
    {
    }

    // Call these only once.
    [[nodiscard]] std::optional<bluetooth::DiscoveredController> Found()
    {
        thread_.join();
        return found_;
    }
    [[nodiscard]] std::optional<bluetooth::DiscoveredController> Stop()
    {
        thread_.request_stop();
        return Found();
    }

  private:
    std::optional<bluetooth::DiscoveredController> found_;
    std::jthread thread_; // Last, so that it ends before what it uses.
};

TEST(WantedControllersTest, GivesEachSessionOnlyItsOwnController)
{
    WantedControllers wanted;
    wanted.SetWatched(false);
    EXPECT_FALSE(wanted.Report(MakeController(0x10))); // Nobody waits yet.
    Session other(wanted, 0x20);
    ASSERT_TRUE(EventuallyNeedsScan(wanted));
    EXPECT_FALSE(wanted.Report(MakeController(0x30)));

    Session session(wanted, 0x10);
    ASSERT_TRUE(EventuallyReported(wanted, 0x10));
    const auto found = session.Found();
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->address, 0x10U);
    EXPECT_FALSE(other.Stop().has_value());
}

TEST(WantedControllersTest, PausesTheScanWhileOneConnects)
{
    WantedControllers wanted;
    Session session(wanted, 0x10);
    EXPECT_TRUE(wanted.NeedsScan(kStart));
    ASSERT_TRUE(EventuallyReported(wanted, 0x10));
    EXPECT_FALSE(wanted.NeedsScan(kStart));
    EXPECT_FALSE(wanted.Report(MakeController(0x10))); // Only once for each attempt.
    EXPECT_TRUE(session.Found().has_value());

    wanted.Release(0x10);
    EXPECT_TRUE(wanted.NeedsScan(kStart));
    wanted.SetWatched(false);
    const Session next(wanted, 0x10);
    EXPECT_TRUE(EventuallyNeedsScan(wanted)); // The next attempt needs a new sighting.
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

    {
        const Session session(wanted, 0x10);
        EXPECT_TRUE(EventuallyNeedsScan(wanted));
    }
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
    {
        const Session session(wanted, 0x20);
        EXPECT_TRUE(EventuallyNeedsScan(wanted));
    }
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
    Session session(wanted, 0x10);
    EXPECT_TRUE(EventuallyNeedsScan(wanted));
    EXPECT_TRUE(wanted.Report(MakeController(0x10)));
    EXPECT_EQ(wanted.Search(kStart), SearchState::Off);
    EXPECT_TRUE(session.Found().has_value());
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
    wanted.SetWatched(false);
    const Session session(wanted, 0x10);
    ASSERT_TRUE(EventuallyNeedsScan(wanted));

    auto controller = MakeController(0x10);
    controller.advertisement.kind = protocol::AdvertisementKind::Reconnection;
    controller.advertisement.hostAddress.fill(std::byte{0x22});
    EXPECT_FALSE(wanted.Report(controller));
    controller.advertisement.hostAddress.fill(std::byte{0x11});
    EXPECT_TRUE(wanted.Report(controller));
}

TEST(WantedControllersTest, WakesASessionOnceItsControllerIsReady)
{
    WantedControllers wanted;
    Session session(wanted, 0x10);
    ASSERT_TRUE(EventuallyReported(wanted, 0x10));
    const auto found = session.Found();
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->address, 0x10U);
    EXPECT_FALSE(wanted.NeedsScan(kStart)); // It connects now.
}

TEST(WantedControllersTest, AStopEndsTheWaiting)
{
    WantedControllers wanted;
    wanted.SetWatched(false);
    Session session(wanted, 0x10);
    ASSERT_TRUE(EventuallyNeedsScan(wanted));
    EXPECT_FALSE(session.Stop().has_value());
    EXPECT_FALSE(wanted.NeedsScan(kStart));
}

TEST(WantedControllersTest, WakesTheScanWhenItIsNeeded)
{
    WantedControllers wanted;
    wanted.SetWatched(false);
    {
        // Without a stop, this ends only if the scan is woken.
        const std::jthread scan([&] { wanted.WaitUntilScanNeeded({}); });
        wanted.SetWatched(true);
    }
    EXPECT_TRUE(wanted.NeedsScan(kStart));

    wanted.SetWatched(false);
    {
        const std::jthread scan(
            [&](const std::stop_token& stopToken) { wanted.WaitUntilScanNeeded(stopToken); });
    }
    EXPECT_FALSE(wanted.NeedsScan(kStart));
}

} // namespace
} // namespace switch2::sessions
