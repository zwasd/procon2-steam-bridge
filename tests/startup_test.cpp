#include "startup.h"

#include <gtest/gtest.h>

namespace switch2::emulation
{
namespace
{

// The tests never change what Windows really starts.
TEST(StartupTest, PutsTheProgramInQuotes)
{
    EXPECT_EQ(MakeStartupCommand(L"C:\\Program Files\\Switch2Tray.exe"),
              L"\"C:\\Program Files\\Switch2Tray.exe\" --at-sign-in");
}

} // namespace
} // namespace switch2::emulation
