#include "server.h"

#include "console.h"
#include "controller_link.h"
#include "network.h"
#include "server_options.h"
#include "session_input.h"

#include "switch2/emulation/usbip_session.h"

#include <windows.h>

#include <timeapi.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <print>
#include <span>

namespace switch2::emulation
{
namespace
{

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

// How often the published descriptors let the host ask for input.
constexpr auto kReportInterval = 4ms;
// A client that connects but never attaches would keep others out.
constexpr auto kAttachTimeout = 2s;

// Windows normally wakes a waiting program only about every 16 ms.
class FineTimer
{
  public:
    FineTimer() : active_(timeBeginPeriod(1) == TIMERR_NOERROR) {}
    ~FineTimer()
    {
        if (active_)
        {
            timeEndPeriod(1);
        }
    }
    FineTimer(const FineTimer&) = delete;
    FineTimer& operator=(const FineTimer&) = delete;
    FineTimer(FineTimer&&) = delete;
    FineTimer& operator=(FineTimer&&) = delete;

  private:
    bool active_;
};

} // namespace

void Serve(const Socket& client, const Options& options, ControllerLink& link)
{
    if (!client.PrepareForSession())
    {
        std::println("Warning: the connection may be slow or hang.");
    }
    const FineTimer fineTimer;
    UsbipSession session;
    if (const auto data = link.data.load(); data)
    {
        session.Controller().UseControllerData(data);
    }
    bool announced = false;
    const auto start = Clock::now();
    auto nextReport = start;
    std::array<char, 4096> buffer{};
    while (!tools::StopRequested() && !session.IsFinished())
    {
        const auto wait = std::chrono::ceil<std::chrono::milliseconds>(nextReport - Clock::now());
        if (client.WaitForInput(std::clamp<std::chrono::milliseconds>(wait, 0ms, kReportInterval)))
        {
            const auto received = client.Receive(buffer);
            if (received.empty())
            {
                break;
            }
            if (!client.SendAll(session.Receive(received)))
            {
                break;
            }
        }
        CopyRequests(session.Controller(), link, Clock::now());
        if (!session.IsAttached() && Clock::now() - start > kAttachTimeout)
        {
            break;
        }
        if (Clock::now() >= nextReport)
        {
            if (PrepareReport(session.Controller(), options, link, start, Clock::now()) &&
                !client.SendAll(session.Tick()))
            {
                break;
            }
            // After a delay, carry on from now instead of sending a burst.
            nextReport = std::max(nextReport + kReportInterval, Clock::now());
        }
        if (!announced && session.IsAttached())
        {
            announced = true;
            std::println("Attached.");
        }
        for (const auto& message : session.Controller().TakeMessages())
        {
            std::println("  {}", message);
        }
    }
    link.rumble.Clear();
    if (announced)
    {
        std::println("Detached.");
    }
}

} // namespace switch2::emulation
