#include "switch2/sessions/saved_volume.h"

#include <optional>

#include <gtest/gtest.h>

namespace switch2::sessions
{
namespace
{

TEST(SavedVolumeTest, AcceptsOnlyAWholeNumberInRange)
{
    EXPECT_EQ(ParseVolume("3\n", 10), 3U);
    EXPECT_EQ(ParseVolume("0", 10), 0U);
    EXPECT_EQ(ParseVolume("10\r\n", 10), 10U);
    for (const char* const damaged :
         {"", "\n", "11", "-1", "3x", " 3", "3 4", "99999999999999999999", "3\n4"})
    {
        EXPECT_EQ(ParseVolume(damaged, 10), std::nullopt) << damaged;
    }
}

} // namespace
} // namespace switch2::sessions
