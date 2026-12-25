#include "options.h"

#include <string_view>
#include <vector>

#include <gtest/gtest.h>

namespace switch2::diagnostic
{
namespace
{

using namespace std::chrono_literals;
using Arguments = std::vector<std::string_view>;

TEST(OptionsTest, ShowsHelpWithoutArguments)
{
    const auto options = ParseOptions({});

    ASSERT_TRUE(options.has_value());
    EXPECT_EQ(options->command, Command::Help);
}

TEST(OptionsTest, UsesSafeDefaults)
{
    const auto options = ParseOptions(Arguments{"capture"});

    ASSERT_TRUE(options.has_value());
    EXPECT_EQ(options->command, Command::Capture);
    EXPECT_EQ(options->duration, 30s);
    EXPECT_EQ(options->report, bluetooth::InputReportKind::Common);
    EXPECT_FALSE(options->device.has_value());
    EXPECT_FALSE(options->showAddresses);
}

TEST(OptionsTest, ReadsEveryOption)
{
    const auto options =
        ParseOptions(Arguments{"capture", "--seconds", "600", "--device", "2", "--report", "09",
                               "--output", "a.csv", "--show-addresses"});

    ASSERT_TRUE(options.has_value());
    EXPECT_EQ(options->duration, 600s);
    EXPECT_EQ(options->device, 2U);
    EXPECT_EQ(options->report, bluetooth::InputReportKind::ProController);
    EXPECT_EQ(options->output, "a.csv");
    EXPECT_TRUE(options->showAddresses);
}

class InvalidOptionsTest : public testing::TestWithParam<Arguments>
{
};

TEST_P(InvalidOptionsTest, IsRejected)
{
    const auto options = ParseOptions(GetParam());

    ASSERT_FALSE(options.has_value());
    EXPECT_FALSE(options.error().empty());
}

INSTANTIATE_TEST_SUITE_P(
    BadInput, InvalidOptionsTest,
    testing::Values(Arguments{"pair"}, Arguments{"scan", "--seconds"},
                    Arguments{"scan", "--seconds", "0"}, Arguments{"scan", "--seconds", "-1"},
                    Arguments{"scan", "--seconds", "5x"}, Arguments{"scan", "--seconds", ""},
                    Arguments{"scan", "--seconds", "99999999999"},
                    Arguments{"inspect", "--device", "0"}, Arguments{"capture", "--report", "07"},
                    Arguments{"capture", "--output", ""}, Arguments{"scan", "--unknown", "1"}));

} // namespace
} // namespace switch2::diagnostic
