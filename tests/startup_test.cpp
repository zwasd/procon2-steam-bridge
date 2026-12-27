#include "startup.h"

#include <gtest/gtest.h>

namespace switch2::tray
{
namespace
{

// The tests never change what Windows really starts.
TEST(StartupTest, PutsTheProgramInQuotes)
{
    EXPECT_EQ(MakeStartupCommand(L"C:\\Program Files\\ProCon2SteamBridge.exe"),
              L"\"C:\\Program Files\\ProCon2SteamBridge.exe\" --at-sign-in");
}

} // namespace
} // namespace switch2::tray
