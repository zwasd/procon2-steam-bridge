#include "switch2/sessions/controller_link.h"
#include "switch2/sessions/server_options.h"

#include <string_view>
#include <vector>

#include <gtest/gtest.h>

namespace switch2::sessions
{
namespace
{

using Arguments = std::vector<std::string_view>;

TEST(ServerOptionsTest, UsesSafeDefaults)
{
    const auto options = ParseOptions({});

    ASSERT_TRUE(options.has_value());
    EXPECT_EQ(options->port, kDefaultPort);
    EXPECT_EQ(options->mode, InputMode::Rebuilt);
    EXPECT_FALSE(options->bluetooth);
    EXPECT_FALSE(options->attach);
    EXPECT_FALSE(options->demo);
    EXPECT_FALSE(options->sound);
    EXPECT_FALSE(options->help);
}

TEST(ServerOptionsTest, ReadsSound)
{
    const auto options = ParseOptions(Arguments{"--bluetooth", "--sound"});
    ASSERT_TRUE(options.has_value());
    EXPECT_TRUE(options->sound);
}

TEST(ServerOptionsTest, ReadsEveryOption)
{
    const auto options = ParseOptions(
        Arguments{"--port", "4000", "--device", "01:02:03:04:05:5A", "--attach", "--native-input"});

    ASSERT_TRUE(options.has_value());
    EXPECT_EQ(options->port, 4000);
    EXPECT_TRUE(options->bluetooth); // Naming a controller asks for one.
    ASSERT_TRUE(options->device.has_value());
    EXPECT_EQ(options->device->address, 0x01020304055AULL);
    EXPECT_FALSE(options->device->lastByteOnly);
    EXPECT_TRUE(options->attach);
    EXPECT_EQ(options->mode, InputMode::Native);
}

class InvalidServerOptionsTest : public testing::TestWithParam<Arguments>
{
};

TEST_P(InvalidServerOptionsTest, IsRejected)
{
    EXPECT_FALSE(ParseOptions(GetParam()).has_value());
}

INSTANTIATE_TEST_SUITE_P(BadInput, InvalidServerOptionsTest,
                         testing::Values(Arguments{"--port"}, Arguments{"--port", "0"},
                                         Arguments{"--port", "65536"}, Arguments{"--port", "12x"},
                                         Arguments{"--device"}, Arguments{"--device", "xyz"},
                                         Arguments{"--unknown"}, Arguments{"--native-input"},
                                         Arguments{"--demo", "--bluetooth"},
                                         Arguments{"--device", "5A"}, Arguments{"--sound"},
                                         Arguments{"--bluetooth", "--native-input", "--sound"},
                                         Arguments{"--demo", "--device", "01:02:03:04:05:5A"}));

} // namespace
} // namespace switch2::sessions
