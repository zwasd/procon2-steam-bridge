#include "server_options.h"

#include "switch2/sessions/controller_link.h"
#include "switch2/sessions/session_settings.h"

#include <string_view>
#include <variant>
#include <vector>

#include <gtest/gtest.h>

namespace switch2::cli
{
namespace
{

using Arguments = std::vector<std::string_view>;

TEST(ServerOptionsTest, UsesSafeDefaults)
{
    const auto options = ParseOptions({});

    ASSERT_TRUE(options.has_value());
    EXPECT_EQ(options->session.port, sessions::kDefaultPort);
    EXPECT_TRUE(std::holds_alternative<sessions::NoInput>(options->session.input));
    EXPECT_FALSE(options->session.attach);
    EXPECT_FALSE(options->sound);
    EXPECT_FALSE(options->help);
}

TEST(ServerOptionsTest, ReadsSound)
{
    const auto options = ParseOptions(Arguments{"--bluetooth", "--sound"});
    ASSERT_TRUE(options.has_value());
    EXPECT_TRUE(options->sound);
    EXPECT_EQ(options->session.ControllerMode(), sessions::InputMode::Rebuilt);
}

TEST(ServerOptionsTest, ReadsDemo)
{
    const auto options = ParseOptions(Arguments{"--demo"});
    ASSERT_TRUE(options.has_value());
    EXPECT_TRUE(std::holds_alternative<sessions::DemoInput>(options->session.input));
    EXPECT_FALSE(options->session.ControllerMode().has_value());
}

TEST(ServerOptionsTest, ReadsEveryOption)
{
    const auto options = ParseOptions(
        Arguments{"--port", "4000", "--device", "01:02:03:04:05:5A", "--attach", "--native-input"});

    ASSERT_TRUE(options.has_value());
    EXPECT_EQ(options->session.port, 4000);
    ASSERT_TRUE(options->device.has_value());
    EXPECT_EQ(options->device->address, 0x01020304055AULL);
    EXPECT_FALSE(options->device->lastByteOnly);
    EXPECT_TRUE(options->session.attach);
    EXPECT_EQ(options->session.ControllerMode(), sessions::InputMode::Native);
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
} // namespace switch2::cli
