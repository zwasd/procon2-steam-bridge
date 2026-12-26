#include "saved_controllers.h"

#include <vector>

#include <gtest/gtest.h>

namespace switch2::emulation
{
namespace
{

using Saved = std::vector<SavedController>;

TEST(SavedControllersTest, ReadsWhatItWrites)
{
    const Saved controllers{{.number = 1, .address = 0x010203040A0B},
                            {.number = 8, .address = 0x010203040A0D, .volume = 10},
                            {.number = 9, .address = 0x010203040A0C, .sound = true, .volume = 3}};
    const auto text = FormatSavedControllers(controllers);
    EXPECT_EQ(
        text,
        "1 01:02:03:04:0A:0B\n8 01:02:03:04:0A:0D volume 10\n9 01:02:03:04:0A:0C volume 3 sound\n");
    EXPECT_EQ(ParseSavedControllers(text), controllers);
    EXPECT_EQ(ParseSavedControllers(""), Saved{});
}

TEST(SavedControllersTest, LeavesOutDamagedLinesOnly)
{
    EXPECT_EQ(ParseSavedControllers("0 01:02:03:04:05:01\n"
                                    "10 01:02:03:04:05:02\n"
                                    "2 5A\n"
                                    "3 01:02:03:04:05\n"
                                    "4 00:00:00:00:00:00\n"
                                    "\n5\n5 \n5 sound\n5  sound\n"
                                    "8 01:02:03:04:05:08 loud\n"
                                    "9 01:02:03:04:05:09 sound sound\n"
                                    "9 01:02:03:04:05:09 volume 11\n"
                                    "9 01:02:03:04:05:09 volume \n"
                                    "9 01:02:03:04:05:09 sound volume 3\n"
                                    "9 volume 3\n"
                                    "6 01:02:03:04:05:06\r\n"
                                    "7 01:02:03:04:05:07"),
              (Saved{{.number = 6, .address = 0x010203040506},
                     {.number = 7, .address = 0x010203040507}}));
}

TEST(SavedControllersTest, KeepsTheFirstOfRepeatedNumbersAndAddresses)
{
    EXPECT_EQ(ParseSavedControllers("1 01:02:03:04:05:06\n"
                                    "1 01:02:03:04:05:07\n"
                                    "2 01:02:03:04:05:06\n"),
              (Saved{{.number = 1, .address = 0x010203040506}}));
}

} // namespace
} // namespace switch2::emulation
