#include "switch2/common/selection.h"

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/advertisement.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include <gtest/gtest.h>

namespace switch2::common
{
namespace
{

using bluetooth::DiscoveredController;
using protocol::AdvertisementKind;

DiscoveredController MakeController(std::uint64_t address,
                                    AdvertisementKind kind = AdvertisementKind::Standard)
{
    DiscoveredController controller;
    controller.address = address;
    controller.advertisement.kind = kind;
    return controller;
}

TEST(SelectionTest, ParsesLastByte)
{
    const auto selector = ParseDeviceSelector("5f");

    ASSERT_TRUE(selector.has_value());
    EXPECT_EQ(selector->address, 0x5FU);
    EXPECT_TRUE(selector->lastByteOnly);
}

TEST(SelectionTest, ParsesFullAddress)
{
    const auto selector = ParseDeviceSelector("01:02:03:04:0A:0B");

    ASSERT_TRUE(selector.has_value());
    EXPECT_EQ(selector->address, 0x010203040A0BULL);
    EXPECT_FALSE(selector->lastByteOnly);
}

class InvalidSelectorTest : public testing::TestWithParam<std::string_view>
{
};

TEST_P(InvalidSelectorTest, IsRejected)
{
    EXPECT_FALSE(ParseDeviceSelector(GetParam()).has_value());
}

INSTANTIATE_TEST_SUITE_P(BadInput, InvalidSelectorTest,
                         testing::Values("", "1", "G1", "-1", "123", "01-02-03-04-0A-0B",
                                         "01:02:03:04:0A:0G", "01:02:03:04:0A:0B:"));

TEST(SelectionTest, UsesSingleControllerInPairingMode)
{
    const std::array found{MakeController(0x10)};

    const auto chosen = ChooseController(found, std::nullopt);

    ASSERT_TRUE(chosen.has_value());
    EXPECT_EQ(chosen->address, 0x10U);
}

TEST(SelectionTest, IsReadyOnlyInPairingModeAndWhenSelected)
{
    const DeviceSelector selected{.address = 0x10, .lastByteOnly = true};
    const auto reconnecting = MakeController(0x10, AdvertisementKind::Reconnection);

    EXPECT_TRUE(IsReadyToConnect(MakeController(0x10), std::nullopt));
    EXPECT_TRUE(IsReadyToConnect(MakeController(0x10), selected));
    EXPECT_FALSE(IsReadyToConnect(MakeController(0x20), selected));
    EXPECT_FALSE(IsReadyToConnect(reconnecting, std::nullopt));
    EXPECT_FALSE(IsReadyToConnect(reconnecting, selected));
}

TEST(SelectionTest, VirtualControllerAcceptsOnlyAProController)
{
    using protocol::ControllerModel;
    auto controller = MakeController(0x10);
    for (const auto model : {ControllerModel::Unknown, ControllerModel::JoyCon2Left,
                             ControllerModel::JoyCon2Right, ControllerModel::GameCubeController})
    {
        controller.advertisement.model = model;
        EXPECT_FALSE(IsProControllerReady(controller, std::nullopt));
    }
    controller.advertisement.model = ControllerModel::ProController2;
    EXPECT_TRUE(IsProControllerReady(controller, std::nullopt));

    // Once connected, another controller with the same last byte is refused.
    controller.address = 0x0102030405AAULL;
    EXPECT_FALSE(IsProControllerReady(controller, DeviceSelector{.address = 0x0102030406AAULL}));
}

TEST(SelectionTest, AcceptsAReconnectionOnlyToThisPc)
{
    constexpr std::uint64_t kThisPc = 0x010203040506;
    for (const auto kind : {AdvertisementKind::Reconnection, AdvertisementKind::WakeConsole})
    {
        auto controller = MakeController(0x10, kind);
        controller.advertisement.hostAddress = {std::byte{1}, std::byte{2}, std::byte{3},
                                                std::byte{4}, std::byte{5}, std::byte{6}};
        EXPECT_TRUE(IsReadyToConnect(controller, std::nullopt, kThisPc));
        EXPECT_FALSE(IsReadyToConnect(controller, std::nullopt, kThisPc + 1));
        EXPECT_FALSE(IsReadyToConnect(controller, std::nullopt));
        EXPECT_FALSE(IsReadyToConnect(controller, DeviceSelector{.address = 0x20}, kThisPc));

        const std::array found{controller};
        EXPECT_TRUE(ChooseController(found, std::nullopt, kThisPc).has_value());
        EXPECT_FALSE(ChooseController(found, std::nullopt, kThisPc + 1).has_value());
    }
    // An unknown address of this PC must not match an advertisement without one.
    EXPECT_FALSE(
        IsReadyToConnect(MakeController(0x10, AdvertisementKind::WakeConsole), std::nullopt, 0));
}

TEST(SelectionTest, RefusesToGuess)
{
    const std::array two{MakeController(0x10), MakeController(0x20)};
    const std::array reconnecting{MakeController(0x10, AdvertisementKind::Reconnection)};
    const std::array waking{MakeController(0x10, AdvertisementKind::WakeConsole)};

    EXPECT_FALSE(ChooseController({}, std::nullopt).has_value());
    EXPECT_FALSE(ChooseController(two, std::nullopt).has_value());
    EXPECT_FALSE(ChooseController(reconnecting, std::nullopt).has_value());
    EXPECT_FALSE(ChooseController(waking, std::nullopt).has_value());
}

TEST(SelectionTest, FindsRequestedControllerOrNothing)
{
    const std::array found{MakeController(0x0110),
                           MakeController(0x0120, AdvertisementKind::Reconnection)};

    const auto chosen =
        ChooseController(found, DeviceSelector{.address = 0x20, .lastByteOnly = true});
    ASSERT_TRUE(chosen.has_value());
    EXPECT_EQ(chosen->address, 0x0120U);

    EXPECT_FALSE(ChooseController(found, DeviceSelector{.address = 0x30, .lastByteOnly = true}));
    // A full address must match completely.
    EXPECT_FALSE(ChooseController(found, DeviceSelector{.address = 0x20, .lastByteOnly = false}));
}

TEST(SelectionTest, NeedsFullAddressWhenLastByteIsShared)
{
    const std::array found{MakeController(0x0110), MakeController(0x0210)};

    EXPECT_FALSE(ChooseController(found, DeviceSelector{.address = 0x10, .lastByteOnly = true}));
    EXPECT_TRUE(ChooseController(found, DeviceSelector{.address = 0x0210, .lastByteOnly = false}));
}

TEST(SelectionTest, ScansUntilTheChosenControllerIsReady)
{
    const auto scan = ScanUntilReady(IsReadyToConnect, DeviceSelector{.address = 0x20}, 0);
    EXPECT_TRUE(scan.onAdvertisement(MakeController(0x20)));
    EXPECT_FALSE(scan.onAdvertisement(MakeController(0x10)));
    EXPECT_FALSE(scan.onAdvertisement(MakeController(0x20, AdvertisementKind::Reconnection)));
    EXPECT_EQ(scan.settleTime.count(), 0);
}

TEST(SelectionTest, WaitsForOtherControllersWhenNoneIsChosen)
{
    EXPECT_GT(ScanUntilReady(IsReadyToConnect, std::nullopt, 0).settleTime.count(), 0);
}

} // namespace
} // namespace switch2::common
