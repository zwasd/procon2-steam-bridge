#include "switch2/protocol/advertisement.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include <gtest/gtest.h>

namespace switch2::protocol
{
namespace
{

using Payload = std::array<std::byte, 24>;

// Published "standard" Pro Controller 2 advertisement, without the company identifier.
Payload StandardPayload()
{
    constexpr std::array<std::uint8_t, 24> raw{0x01, 0x00, 0x03, 0x7e, 0x05, 0x69, 0x20, 0x00,
                                               0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                               0x0f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    Payload payload{};
    for (std::size_t i = 0; i < raw.size(); ++i)
    {
        payload[i] = std::byte{raw[i]};
    }
    return payload;
}

// Adds a made-up host address, sent least significant byte first.
Payload PayloadWithHost()
{
    Payload payload = StandardPayload();
    for (std::size_t i = 0; i < 6; ++i)
    {
        payload[10 + i] = static_cast<std::byte>(i + 1);
    }
    return payload;
}

TEST(AdvertisementTest, ParsesStandardProController)
{
    const auto result = ParseControllerAdvertisement(kNintendoCompanyId, StandardPayload());

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->model, ControllerModel::ProController2);
    EXPECT_EQ(result->productId, 0x2069);
    EXPECT_EQ(result->kind, AdvertisementKind::Standard);
}

TEST(AdvertisementTest, ParsesReconnectionAndReversesHostAddress)
{
    const auto result = ParseControllerAdvertisement(kNintendoCompanyId, PayloadWithHost());

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->kind, AdvertisementKind::Reconnection);
    const std::array expected{std::byte{6}, std::byte{5}, std::byte{4},
                              std::byte{3}, std::byte{2}, std::byte{1}};
    EXPECT_EQ(result->hostAddress, expected);
}

TEST(AdvertisementTest, ParsesWakeRequest)
{
    Payload payload = PayloadWithHost();
    payload[9] = std::byte{0x81};

    const auto result = ParseControllerAdvertisement(kNintendoCompanyId, payload);

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->kind, AdvertisementKind::WakeConsole);
}

TEST(AdvertisementTest, RecognisesEveryModel)
{
    const auto modelFor = [](std::uint8_t productIdLow) {
        Payload payload = StandardPayload();
        payload[5] = std::byte{productIdLow};
        return ParseControllerAdvertisement(kNintendoCompanyId, payload)
            .transform([](const auto& advertisement) { return advertisement.model; });
    };

    EXPECT_EQ(modelFor(0x66), ControllerModel::JoyCon2Right);
    EXPECT_EQ(modelFor(0x67), ControllerModel::JoyCon2Left);
    EXPECT_EQ(modelFor(0x69), ControllerModel::ProController2);
    EXPECT_EQ(modelFor(0x73), ControllerModel::GameCubeController);
}

TEST(AdvertisementTest, KeepsUnknownProductId)
{
    Payload payload = StandardPayload();
    payload[5] = std::byte{0xFF};

    const auto result = ParseControllerAdvertisement(kNintendoCompanyId, payload);

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->model, ControllerModel::Unknown);
    EXPECT_EQ(result->productId, 0x20FF);
}

TEST(AdvertisementTest, RejectsOtherCompany)
{
    const auto result = ParseControllerAdvertisement(0x004C, StandardPayload());

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), AdvertisementError::WrongCompany);
}

TEST(AdvertisementTest, RejectsOtherVendor)
{
    Payload payload = StandardPayload();
    payload[3] = std::byte{0x7F};

    const auto result = ParseControllerAdvertisement(kNintendoCompanyId, payload);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), AdvertisementError::WrongVendor);
}

class AdvertisementLengthTest : public testing::TestWithParam<std::size_t>
{
};

TEST_P(AdvertisementLengthTest, HandlesEveryLength)
{
    constexpr std::size_t minimumLength = 16;
    const Payload payload = StandardPayload();

    const auto result = ParseControllerAdvertisement(
        kNintendoCompanyId, std::span<const std::byte>(payload).first(GetParam()));

    if (GetParam() < minimumLength)
    {
        ASSERT_FALSE(result.has_value());
        EXPECT_EQ(result.error(), AdvertisementError::Truncated);
    }
    else
    {
        EXPECT_TRUE(result.has_value());
    }
}

INSTANTIATE_TEST_SUITE_P(AllLengths, AdvertisementLengthTest,
                         testing::Range(std::size_t{0}, std::size_t{25}));

} // namespace
} // namespace switch2::protocol
