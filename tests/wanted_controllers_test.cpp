#include "wanted_controllers.h"

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/advertisement.h"

#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

namespace switch2::emulation
{
namespace
{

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
    EXPECT_FALSE(wanted.IsConnecting());
    EXPECT_TRUE(wanted.Report(MakeController(0x10)));
    EXPECT_TRUE(wanted.IsConnecting());
    EXPECT_FALSE(wanted.Report(MakeController(0x10))); // Only once for each attempt.

    wanted.Release(0x10);
    EXPECT_FALSE(wanted.IsConnecting());
    EXPECT_FALSE(wanted.Find(0x10).has_value()); // The next attempt needs a new sighting.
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
} // namespace switch2::emulation
