#include "switch2/sessions/usbip_client.h"

#include <gtest/gtest.h>

namespace switch2::sessions
{
namespace
{

TEST(UsbipClientTest, AttachesOnceInLowLatencyModeFromThisPcOnly)
{
    EXPECT_EQ(MakeAttachCommand(L"C:\\Program Files\\USBip\\usbip.exe", 3241, "1-1"),
              L"\"C:\\Program Files\\USBip\\usbip.exe\" --tcp-port 3241 attach -r 127.0.0.1 "
              L"-b 1-1 --once --receive-mode low-latency");
}

} // namespace
} // namespace switch2::sessions
