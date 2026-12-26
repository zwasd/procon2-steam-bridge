#include "server.h"

#include "attach_schedule.h"
#include "controller_link.h"
#include "network.h"
#include "report_schedule.h"
#include "server_options.h"
#include "session_input.h"
#include "usbip_client.h"

#include "switch2/emulation/usbip_session.h"

#include <windows.h>

#include <timeapi.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace switch2::emulation
{
namespace
{

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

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

// When the newest input arrived. Nothing if that does not matter, because native reports queue up
// and the demo changes all the time.
std::optional<Clock::time_point> NewestInput(const Options& options, const ControllerLink& link)
{
    const bool rebuilds = options.bluetooth && options.mode == InputMode::Rebuilt && !options.demo;
    return rebuilds ? link.input.ReceivedAt() : std::nullopt;
}

// Sends an input report if one is due. False once the client has left.
bool SendReport(const Socket& client, UsbipSession& session, const Options& options,
                ControllerLink& link, ReportSchedule& schedule)
{
    // Asked before the input itself. If more arrives in between, it is only sent again.
    const auto newest = NewestInput(options, link);
    if (!schedule.IsDue(newest, Clock::now()))
    {
        return true;
    }
    std::vector<std::byte> report;
    if (PrepareReport(session.Controller(), options, link, schedule.Start(), Clock::now()))
    {
        report = session.Tick();
    }
    if (report.empty())
    {
        schedule.NotSent(Clock::now());
        return true;
    }
    if (!client.SendAll(report))
    {
        return false;
    }
    if (const auto delay = schedule.Sent(newest, Clock::now()); delay)
    {
        link.status.CountDelay(*delay);
    }
    return true;
}

// Shows the virtual controller to one client, until it leaves or a stop is requested. If this
// program attached it, also ends once `schedule` says that the real controller is gone.
void Serve(const Socket& client, const Options& options, ControllerLink& link,
           AttachSchedule& schedule, const std::stop_token& stopToken)
{
    if (!client.PrepareForSession())
    {
        link.status.Warn("the connection to usbip-win2 may be slow or hang");
    }
    const FineTimer fineTimer;
    UsbipSession session(options.number);
    if (const auto data = link.data.load(); data)
    {
        session.Controller().UseControllerData(data);
    }
    bool announced = false;
    const auto start = Clock::now();
    ReportSchedule reports(start);
    const ClientWait clientWait(client, link.inputArrived.Handle());
    while (!stopToken.stop_requested() && !session.IsFinished())
    {
        if (clientWait.Wait(reports.WaitTime(Clock::now())) && !AnswerClient(client, session))
        {
            break;
        }
        const auto now = Clock::now();
        CopyRequests(session.Controller(), link, now);
        schedule.Update(IsControllerConnected(options, link, now), now);
        if ((options.attach && schedule.IsGone()) ||
            (!session.IsAttached() && now - start > kAttachTimeout))
        {
            break;
        }
        if (!SendReport(client, session, options, link, reports))
        {
            break;
        }
        if (!announced && session.IsAttached())
        {
            announced = true;
            link.status.SetAttached(true);
            link.status.Inform("Attached.");
        }
        for (const auto& message : session.Controller().TakeMessages())
        {
            link.status.Inform("  " + message);
        }
    }
    link.rumble.Clear();
    if (announced)
    {
        link.status.SetAttached(false);
        link.status.Inform("Detached.");
    }
}

} // namespace

std::expected<void, std::string> ServeClients(const Socket& listener, const Options& options,
                                              ControllerLink& link,
                                              const std::stop_token& stopToken)
{
    std::optional<AttachProcess> attaching;
    AttachSchedule schedule;
    while (!stopToken.stop_requested())
    {
        const auto now = Clock::now();
        schedule.Update(IsControllerConnected(options, link, now), now);
        // The host reads the controller's data as soon as it attaches, so have it ready.
        const bool lacksData =
            options.bluetooth && options.mode == InputMode::Native && !link.data.load();
        if (lacksData || (options.attach && schedule.IsGone()))
        {
            std::this_thread::sleep_for(100ms);
            continue;
        }
        if (options.attach && schedule.TakeAttach())
        {
            auto started = AttachProcess::Start(options.port, kBusId, !options.inMenu);
            if (!started)
            {
                return std::unexpected(started.error());
            }
            attaching.emplace(std::move(*started));
        }
        if (attaching && attaching->HasFailed())
        {
            link.status.Warn("usbip-win2 could not attach the controller");
        }
        if (!listener.WaitForInput(200ms))
        {
            continue;
        }
        const Socket client(accept(listener.Get(), nullptr, nullptr));
        if (client.IsValid())
        {
            Serve(client, options, link, schedule, stopToken);
            if (options.attach && schedule.IsGone())
            {
                link.status.Inform("Removed from Windows until the controller is back.");
            }
        }
    }
    return {};
}

} // namespace switch2::emulation
