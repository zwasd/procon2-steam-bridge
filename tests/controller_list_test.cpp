#include "controller_list.h"

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/advertisement.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>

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

constexpr ControllerList::Clock::time_point kStart{10s};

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
    const auto text = list.Format(0, "", kStart);
    EXPECT_THAT(text, HasSubstr("01:02:03:04:0A:0B"));
    EXPECT_THAT(text, HasSubstr("signal  ready"));
}

TEST(ControllerListTest, ChoosesByNumberOnly)
{
    ControllerList list;
    list.Add(MakeController(0x10), kStart);
    list.Add(MakeController(0x20), kStart);
    EXPECT_EQ(list.Choose('1'), 0x10U);
    EXPECT_EQ(list.Choose('2'), 0x20U);
    for (const char key : {'0', '3', '9', 'a', '\r', '\0', '\xE0'})
    {
        EXPECT_EQ(list.Choose(key), std::nullopt);
    }
}

TEST(ControllerListTest, KeepsNumbersWhenAControllerIsSeenAgain)
{
    ControllerList list;
    list.Add(MakeController(0x10), kStart);
    list.Add(MakeController(0x20), kStart);
    list.Add(MakeController(0x10), kStart + 1s);
    EXPECT_EQ(list.Choose('1'), 0x10U);
    EXPECT_EQ(list.Choose('3'), std::nullopt);
}

TEST(ControllerListTest, IgnoresOtherModels)
{
    ControllerList list;
    list.Add(MakeController(0x10, ControllerModel::JoyCon2Left), kStart);
    list.Add(MakeController(0x20, ControllerModel::Unknown), kStart);
    EXPECT_EQ(list.Choose('1'), std::nullopt);
    EXPECT_THAT(list.Format(0, "", kStart), HasSubstr("Looking for controllers"));
}

TEST(ControllerListTest, SaysWhenAControllerIsNoLongerReady)
{
    ControllerList list;
    list.Add(MakeController(0x10), kStart);
    EXPECT_THAT(list.Format(0, "", kStart + 6s), HasSubstr("not ready"));
    // It can still be picked: the program then waits for it.
    EXPECT_EQ(list.Choose('1'), 0x10U);
}

TEST(ControllerListTest, SaysWhenAControllerLooksForAnotherHost)
{
    auto controller = MakeController(0x10);
    controller.advertisement.kind = AdvertisementKind::Reconnection;
    ControllerList list;
    list.Add(controller, kStart);
    EXPECT_THAT(list.Format(0x99, "", kStart), HasSubstr("looking for another"));
}

TEST(ControllerListTest, IsReadyAfterAButtonPressIfPairedWithThisPc)
{
    auto controller = MakeController(0x10);
    controller.advertisement.kind = AdvertisementKind::Reconnection;
    controller.advertisement.hostAddress.fill(std::byte{0x11});
    ControllerList list;
    list.Add(controller, kStart);
    EXPECT_THAT(list.Format(0x111111111111, "", kStart), HasSubstr("signal  ready"));
    EXPECT_THAT(list.Format(0x222222222222, "", kStart), HasSubstr("looking for another"));
}

TEST(ControllerListTest, ReusesOnlyNumbersThatAreLongUnused)
{
    ControllerList list;
    for (std::uint64_t address = 1; address <= ControllerList::kMaximumEntries; ++address)
    {
        list.Add(MakeController(address), kStart + (address == 1 ? 0s : 30s));
    }
    list.Add(MakeController(0x50), kStart + 60s);
    EXPECT_EQ(list.Choose('1'), 1U);
    list.Add(MakeController(0x50), kStart + 61s);
    EXPECT_EQ(list.Choose('1'), 0x50U);
    EXPECT_EQ(list.Choose('2'), 2U);
}

TEST(ControllerListTest, ShowsAProblem)
{
    const ControllerList list;
    EXPECT_THAT(list.Format(0, "Bluetooth is turned off", kStart), HasSubstr("turned off"));
    EXPECT_THAT(list.Format(0, "", kStart), Not(HasSubstr("Problem")));
}

} // namespace
} // namespace switch2::emulation
