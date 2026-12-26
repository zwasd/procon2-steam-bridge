#include "sound_file.h"

#include <cstddef>
#include <sstream>
#include <string>

#include <gtest/gtest.h>

namespace switch2::diagnostic
{
namespace
{

std::string Line(const std::string& start)
{
    return start + std::string(480 - start.size(), '0') + '\n';
}

TEST(SoundFileTest, ReadsPackets)
{
    std::istringstream input(Line("fcfffe") + Line("FC01"));
    const auto packets = ReadSoundFile(input);
    ASSERT_TRUE(packets.has_value());
    ASSERT_EQ(packets->size(), 2U);
    EXPECT_EQ(packets->front().at(1), std::byte{0xFF});
    EXPECT_EQ(packets->back().at(1), std::byte{0x01});
}

TEST(SoundFileTest, RefusesAnythingElse)
{
    for (const auto& text : {std::string(), Line("f8"), Line("fcxx"), Line("fc-1"),
                             std::string("fcfffe\n"), Line("fc") + "0"})
    {
        std::istringstream input(text);
        EXPECT_FALSE(ReadSoundFile(input).has_value()) << text;
    }
}

} // namespace
} // namespace switch2::diagnostic
