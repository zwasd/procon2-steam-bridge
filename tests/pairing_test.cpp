#include "switch2/protocol/pairing.h"

#include "switch2/bluetooth/pairing_crypto.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <vector>

#include <gtest/gtest.h>

namespace switch2::protocol
{
namespace
{

std::vector<std::byte> Bytes(std::initializer_list<unsigned> values)
{
    std::vector<std::byte> bytes;
    std::ranges::transform(values, std::back_inserter(bytes),
                           [](unsigned value) { return static_cast<std::byte>(value); });
    return bytes;
}

PairingKey Key(std::initializer_list<unsigned> values)
{
    PairingKey key{};
    std::ranges::copy(Bytes(values), key.begin());
    return key;
}

// 00, 01, 02 and so on.
PairingKey CountingKey()
{
    return Key({0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15});
}

const PairingKey kFixedKey = Key({0x5C, 0xF6, 0xEE, 0x79, 0x2C, 0xDF, 0x05, 0xE1, 0xBA, 0x2B, 0x63,
                                  0x25, 0xC4, 0x1A, 0x5F, 0x10});

TEST(PairingTest, BuildsExactlyTheDocumentedBytes)
{
    EXPECT_TRUE(std::ranges::equal(
        MakeSendHostAddress(0xAABBCCDDEEFF),
        Bytes({0x15, 0x91, 1,    1,    0,    0x0E, 0,    0,    0,    2,    0xFF,
               0xEE, 0xDD, 0xCC, 0xBB, 0xAA, 0xFF, 0xEE, 0xDD, 0xCC, 0xBB, 0xAA})));
    EXPECT_TRUE(std::ranges::equal(MakeSendHostKey(CountingKey()),
                                   Bytes({0x15, 0x91, 1, 4, 0, 0x11, 0,  0,  0,  0,  1,  2, 3,
                                          4,    5,    6, 7, 8, 9,    10, 11, 12, 13, 14, 15})));
    EXPECT_TRUE(std::ranges::equal(MakeSendChallenge(CountingKey()),
                                   Bytes({0x15, 0x91, 1, 2, 0, 0x11, 0,  0,  0,  0,  1,  2, 3,
                                          4,    5,    6, 7, 8, 9,    10, 11, 12, 13, 14, 15})));
    EXPECT_TRUE(std::ranges::equal(MakeFinishPairing(), Bytes({0x15, 0x91, 1, 3, 0, 1, 0, 0, 0})));
}

TEST(PairingTest, CombinesAndReversesTheKeys)
{
    const auto input = MakeChallengeInput(PairingKey{}, CountingKey());
    auto reversedKey = kFixedKey;
    std::ranges::reverse(reversedKey);
    EXPECT_EQ(input.key, reversedKey);
    EXPECT_EQ(input.data, Key({15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0}));

    EXPECT_EQ(MakeChallengeInput(kFixedKey, {}).key, PairingKey{});
}

// From FIPS 197, appendix C.1.
TEST(PairingTest, EncryptsLikeThePublishedExample)
{
    const auto result =
        bluetooth::Encrypt({.key = CountingKey(),
                            .data = Key({0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99,
                                         0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF})});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(*result, Key({0x69, 0xC4, 0xE0, 0xD8, 0x6A, 0x7B, 0x04, 0x30, 0xD8, 0xCD, 0xB7, 0x80,
                            0x70, 0xB4, 0xC5, 0x5A}));
}

TEST(PairingTest, RandomKeysDiffer)
{
    const auto first = bluetooth::MakeRandomKey();
    const auto second = bluetooth::MakeRandomKey();
    ASSERT_TRUE(first.has_value());
    ASSERT_TRUE(second.has_value());
    EXPECT_NE(*first, *second);
}

TEST(PairingTest, FindsAnAnswerOnlyAfterTheHeader)
{
    auto reply = Bytes({0x15, 0x01, 0x01, 0x04, 0x10, 0x78, 0, 0, 0});
    EXPECT_FALSE(HasControllerKey(reply));
    EXPECT_FALSE(HasControllerKey({}));
    std::ranges::copy(kFixedKey, std::back_inserter(reply));
    EXPECT_TRUE(HasControllerKey(reply));
    EXPECT_FALSE(HasAnswer(reply, CountingKey()));

    reply.pop_back();
    EXPECT_FALSE(HasControllerKey(reply));
}

std::vector<std::byte> HostsReply(unsigned count)
{
    auto reply = Bytes({0x02, 0x01, 0x01, 0x01, 0x10, 0x78, 0, 0, 0x40, 0, 0, 0, 0, 0xA0, 0x1F, 0});
    reply.resize(16 + 0x40);
    reply.at(16) = static_cast<std::byte>(count);
    std::ranges::copy(Bytes({1, 2, 3, 4, 5, 6}), reply.begin() + 16 + 0x08);
    std::ranges::copy(Bytes({1, 2, 3, 4, 5, 5}), reply.begin() + 16 + 0x30);
    return reply;
}

TEST(PairingTest, ReadsPairedHosts)
{
    using Hosts = std::vector<std::uint64_t>;
    EXPECT_EQ(ParsePairedHostsReply(HostsReply(0)), Hosts{});
    EXPECT_EQ(ParsePairedHostsReply(HostsReply(0xFF)), Hosts{});
    EXPECT_EQ(ParsePairedHostsReply(HostsReply(1)), Hosts{0x010203040506});
    EXPECT_EQ(ParsePairedHostsReply(HostsReply(2)), (Hosts{0x010203040506, 0x010203040505}));

    EXPECT_FALSE(ParsePairedHostsReply(HostsReply(3)).has_value());
    EXPECT_FALSE(ParsePairedHostsReply({}).has_value());
}

} // namespace
} // namespace switch2::protocol
