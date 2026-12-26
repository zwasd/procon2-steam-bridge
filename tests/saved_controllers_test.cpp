#include "switch2/sessions/saved_controllers.h"

#include <string>
#include <vector>

#include <gtest/gtest.h>

namespace switch2::sessions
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

TEST(SavedControllersTest, ReadsNames)
{
    const Saved controllers{
        {.number = 1, .address = 0x010203040A0B, .name = "Blue pad"},
        {.number = 2, .address = 0x010203040A0C, .sound = true, .volume = 3, .name = "a name b"}};
    const auto text = FormatSavedControllers(controllers);
    EXPECT_EQ(text, "1 01:02:03:04:0A:0B name Blue pad\n"
                    "2 01:02:03:04:0A:0C volume 3 sound name a name b\n");
    EXPECT_EQ(ParseSavedControllers(text), controllers);
    EXPECT_EQ(ParseSavedControllers("1 01:02:03:04:0A:0B name  \r\n"),
              (Saved{{.number = 1, .address = 0x010203040A0B}}));
}

TEST(SavedControllersTest, RemovesRepeatedNames)
{
    EXPECT_EQ(ParseSavedControllers("1 01:02:03:04:05:01 name Pad\n"
                                    "2 01:02:03:04:05:02 name pad\n"
                                    "3 01:02:03:04:05:03 name Controller 4\n"),
              (Saved{{.number = 1, .address = 0x010203040501, .name = "Pad"},
                     {.number = 2, .address = 0x010203040502},
                     {.number = 3, .address = 0x010203040503}}));
}

TEST(SavedControllersTest, CleansNames)
{
    EXPECT_EQ(CleanName("  Blue pad "), "Blue pad");
    EXPECT_EQ(CleanName("a\nb\x1b[2J\x7F"), "ab[2J");
    EXPECT_EQ(CleanName("a\xC2\x9B"
                        "b"),
              "ab"); // A control character of two bytes.
    EXPECT_EQ(CleanName("\xC2\xC2\x9B\x9B"), "");
    EXPECT_EQ(CleanName("\xC3\x84"), "\xC3\x84"); // A letter of two bytes.
    EXPECT_EQ(CleanName(" \t "), "");
    // Never half a character.
    const std::string letters(kMaximumNameLength - 1, 'a');
    EXPECT_EQ(CleanName(letters + "\xC3\x84"), letters);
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
} // namespace switch2::sessions
