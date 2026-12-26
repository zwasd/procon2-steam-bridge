#include "server.h"

#include "attach_schedule.h"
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

// False once the client has left.
bool AnswerClient(const Socket& client, UsbipSession& session)
{
    std::array<char, 4096> buffer{};
    const auto received = client.Receive(buffer);
    return !received.empty() && client.SendAll(session.Receive(received));
}

} // namespace

void Serve(const Socket& client, const Options& options, ControllerLink& link,
           AttachSchedule& schedule)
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
    while (!tools::StopRequested() && !session.IsFinished())
    {
        const auto wait = std::chrono::ceil<std::chrono::milliseconds>(nextReport - Clock::now());
        if (client.WaitForInput(std::clamp<std::chrono::milliseconds>(wait, 0ms, kReportInterval)))
        {
            if (!AnswerClient(client, session))
            {
                break;
            }
        }
        const auto now = Clock::now();
        CopyRequests(session.Controller(), link, now);
        schedule.Update(IsControllerConnected(options, link, now), now);
        if ((options.attach && schedule.IsGone()) ||
            (!session.IsAttached() && now - start > kAttachTimeout))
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
        const auto messages = session.Controller().TakeMessages();
        for (const auto& message : options.showCommands ? messages : decltype(messages){})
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
