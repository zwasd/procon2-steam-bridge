#include "options.h"

#include "switch2/protocol/input_report.h"

#include <chrono>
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
    EXPECT_EQ(options->report, protocol::InputReportKind::Common);
    EXPECT_FALSE(options->device.has_value());
    EXPECT_FALSE(options->showAddresses);
}

TEST(OptionsTest, ReadsEveryOption)
{
    const auto options =
        ParseOptions(Arguments{"capture", "--seconds", "600", "--device", "5F", "--report", "09",
                               "--output", "a.csv", "--show-addresses"});

    ASSERT_TRUE(options.has_value());
    EXPECT_EQ(options->duration, 600s);
    ASSERT_TRUE(options->device.has_value());
    EXPECT_EQ(options->device->address, 0x5FU);
    EXPECT_EQ(options->report, protocol::InputReportKind::ProController);
    EXPECT_EQ(options->output, "a.csv");
    EXPECT_TRUE(options->showAddresses);
}

TEST(OptionsTest, AcceptsBoundariesAndExplicitDefaults)
{
    const auto scan = ParseOptions(Arguments{"scan"});
    const auto longest = ParseOptions(Arguments{"capture", "--seconds", "86400", "--report", "05"});
    const auto help = ParseOptions(Arguments{"--help"});

    ASSERT_TRUE(scan.has_value());
    ASSERT_TRUE(longest.has_value());
    ASSERT_TRUE(help.has_value());
    EXPECT_EQ(scan->duration, 10s);
    EXPECT_EQ(longest->duration, 86400s);
    EXPECT_EQ(longest->report, protocol::InputReportKind::Common);
    EXPECT_EQ(help->command, Command::Help);
}

TEST(OptionsTest, SendsCommandsOnlyWhenAsked)
{
    const auto plain = ParseOptions(Arguments{"capture"});
    const auto motion = ParseOptions(Arguments{"capture", "--motion", "--seconds", "5"});

    ASSERT_TRUE(plain.has_value());
    ASSERT_TRUE(motion.has_value());
    EXPECT_FALSE(plain->motion);
    EXPECT_TRUE(motion->motion);
    EXPECT_EQ(motion->duration, 5s);
}

TEST(OptionsTest, RumbleTakesOnlyADevice)
{
    const auto options = ParseOptions(Arguments{"rumble", "--device", "5F"});

    ASSERT_TRUE(options.has_value());
    EXPECT_EQ(options->command, Command::Rumble);
    EXPECT_TRUE(options->device.has_value());
}

TEST(OptionsTest, PairChangesNothingUnlessAsked)
{
    const auto look = ParseOptions(Arguments{"pair"});
    const auto replace = ParseOptions(Arguments{"pair", "--replace-console", "--device", "5F"});

    ASSERT_TRUE(look.has_value());
    ASSERT_TRUE(replace.has_value());
    EXPECT_EQ(look->command, Command::Pair);
    EXPECT_FALSE(look->replaceConsole);
    EXPECT_TRUE(replace->replaceConsole);
}

TEST(OptionsTest, SoundIsSentOnlyWhenAsked)
{
    const auto look = ParseOptions(Arguments{"sound", "--file", "a.txt"});
    const auto send = ParseOptions(Arguments{"sound", "--file", "a.txt", "--send"});

    ASSERT_TRUE(look.has_value());
    ASSERT_TRUE(send.has_value());
    EXPECT_EQ(look->sound, "a.txt");
    EXPECT_FALSE(look->sendSound);
    EXPECT_TRUE(send->sendSound);
    EXPECT_EQ(ParseOptions(Arguments{"battery"})->command, Command::Battery);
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
    testing::Values(Arguments{"unpair"}, Arguments{"scan", "--seconds"},
                    Arguments{"scan", "--seconds", "0"}, Arguments{"scan", "--seconds", "-1"},
                    Arguments{"scan", "--seconds", "5x"}, Arguments{"scan", "--seconds", ""},
                    Arguments{"scan", "--seconds", "99999999999"},
                    Arguments{"inspect", "--device", "0"}, Arguments{"scan", "--device", "5F"},
                    Arguments{"inspect", "--seconds", "5"}, Arguments{"scan", "--report", "05"},
                    Arguments{"scan", "--seconds", "86401"}, Arguments{"capture", "--report", "07"},
                    Arguments{"capture", "--output", ""}, Arguments{"scan", "--unknown", "1"},
                    Arguments{"inspect", "--motion"}, Arguments{"rumble", "--seconds", "5"},
                    Arguments{"capture", "--replace-console"}, Arguments{"sound"},
                    Arguments{"sound", "--file"}, Arguments{"battery", "--send"}));

} // namespace
} // namespace switch2::diagnostic
