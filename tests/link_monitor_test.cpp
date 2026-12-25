#include "switch2/bluetooth/link_monitor.h"

#include <gtest/gtest.h>

namespace switch2::bluetooth
{
namespace
{

TEST(LinkMonitorTest, StaysUpAfterNormalConnection)
{
    LinkMonitor monitor;
    monitor.OnStatusChanged(true);
    monitor.Arm(true);

    EXPECT_FALSE(monitor.WasDropped());
}

TEST(LinkMonitorTest, AcceptsLateEventForInitialConnection)
{
    LinkMonitor monitor;
    monitor.Arm(true);
    monitor.OnStatusChanged(true);

    EXPECT_FALSE(monitor.WasDropped());
}

TEST(LinkMonitorTest, ForgetsDropsWhileConnecting)
{
    LinkMonitor monitor;
    monitor.OnStatusChanged(true);
    monitor.OnStatusChanged(false);
    monitor.Arm(true);
    monitor.OnStatusChanged(true); // Late event for the successful retry.

    EXPECT_FALSE(monitor.WasDropped());
}

TEST(LinkMonitorTest, ReportsLinkLostBeforeArming)
{
    LinkMonitor monitor;
    monitor.OnStatusChanged(true);
    monitor.Arm(false);

    EXPECT_TRUE(monitor.WasDropped());
}

TEST(LinkMonitorTest, RemembersDropAfterReconnection)
{
    LinkMonitor monitor;
    monitor.OnStatusChanged(true);
    monitor.Arm(true);
    monitor.OnStatusChanged(false);
    monitor.OnStatusChanged(true);

    EXPECT_TRUE(monitor.WasDropped());
}

TEST(LinkMonitorTest, DetectsDropThatWasAlreadyRepaired)
{
    LinkMonitor monitor;
    monitor.OnStatusChanged(true);
    monitor.Arm(true);
    monitor.OnStatusChanged(true); // Windows reconnected before the handler looked.

    EXPECT_TRUE(monitor.WasDropped());
}

} // namespace
} // namespace switch2::bluetooth
