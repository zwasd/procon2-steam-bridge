#include "switch2/bluetooth/types.h"

#include <cstdint>

#include <gtest/gtest.h>

namespace switch2::bluetooth
{
namespace
{

constexpr std::uint64_t kAddress = 0x010203040A0BULL;

TEST(AddressTest, ShowsFullAddressWhenAsked)
{
    EXPECT_EQ(FormatAddress(kAddress, AddressDisplay::Full), "01:02:03:04:0A:0B");
}

TEST(AddressTest, RedactsAllButLastByte)
{
    EXPECT_EQ(FormatAddress(kAddress, AddressDisplay::Redacted), "**:**:**:**:**:0B");
}

} // namespace
} // namespace switch2::bluetooth
