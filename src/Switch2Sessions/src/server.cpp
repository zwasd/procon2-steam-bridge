#include "switch2/sessions/server.h"

#include "switch2/common/fine_timer.h"
#include "switch2/emulation/usbip_session.h"
#include "switch2/sessions/attach_schedule.h"
#include "switch2/sessions/controller_link.h"
#include "switch2/sessions/network.h"
#include "switch2/sessions/report_schedule.h"
#include "switch2/sessions/session_input.h"
#include "switch2/sessions/session_settings.h"
#include "switch2/sessions/usbip_client.h"

#include <windows.h>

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

namespace switch2::sessions
{
namespace
{

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

// A client that connects but never attaches would keep others out.
constexpr auto kAttachTimeout = 2s;

// False once the client has left.
bool AnswerClient(const Socket& client, emulation::UsbipSession& session)
{
    std::array<char, 4096> buffer{};
    const auto received = client.Receive(buffer);
    return !received.empty() && client.SendAll(session.Receive(received));
}

// When the newest input arrived. Nothing if that does not matter, because native reports queue up
// and the demo changes all the time.
std::optional<Clock::time_point> NewestInput(const SessionSettings& settings,
                                             const ControllerLink& link)
{
    const bool rebuilds =
        settings.bluetooth && settings.mode == InputMode::Rebuilt && !settings.demo;
    return rebuilds ? link.input.ReceivedAt() : std::nullopt;
}

// Sends an input report if one is due. False once the client has left.
bool SendReport(const Socket& client, emulation::UsbipSession& session,
                const SessionSettings& settings, ControllerLink& link, ReportSchedule& schedule)
{
    // Asked before the input itself. If more arrives in between, it is only sent again.
    const auto newest = NewestInput(settings, link);
    if (!schedule.IsDue(newest, Clock::now()))
    {
        return true;
    }
    std::vector<std::byte> report;
    if (PrepareReport(session.Controller(), settings, link, schedule.Start(), Clock::now()))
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
void Serve(const Socket& client, const SessionSettings& settings, ControllerLink& link,
           AttachSchedule& schedule, const std::stop_token& stopToken)
{
    if (!client.PrepareForSession())
    {
        link.status.Warn("the connection to usbip-win2 may be slow or hang");
    }
    const common::FineTimer fineTimer;
    emulation::UsbipSession session(settings.number);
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
        const auto waitTime = reports.WaitTime(NewestInput(settings, link), Clock::now());
        if (clientWait.Wait(waitTime) && !AnswerClient(client, session))
        {
            break;
        }
        const auto now = Clock::now();
        CopyRequests(session.Controller(), link, now);
        schedule.Update(IsControllerConnected(settings, link, now), now);
        if ((settings.attach && schedule.IsGone()) ||
            (!session.IsAttached() && now - start > kAttachTimeout))
        {
            break;
        }
        if (!SendReport(client, session, settings, link, reports))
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

std::expected<void, std::string> ServeClients(const Socket& listener,
                                              const SessionSettings& settings, ControllerLink& link,
                                              const std::stop_token& stopToken)
{
    // Otherwise input is late when other programs keep every core busy. It works without this too.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    std::optional<AttachProcess> attaching;
    AttachSchedule schedule;
    while (!stopToken.stop_requested())
    {
        const auto now = Clock::now();
        schedule.Update(IsControllerConnected(settings, link, now), now);
        // The host reads the controller's data as soon as it attaches, so have it ready.
        const bool lacksData =
            settings.bluetooth && settings.mode == InputMode::Native && !link.data.load();
        if (lacksData || (settings.attach && schedule.IsGone()))
        {
            std::this_thread::sleep_for(100ms);
            continue;
        }
        if (settings.attach && schedule.TakeAttach())
        {
            auto started = AttachProcess::Start(settings.port, emulation::kBusId, !settings.quiet);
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
            Serve(client, settings, link, schedule, stopToken);
            if (settings.attach && schedule.IsGone())
            {
                link.status.Inform("Removed from Windows until the controller is back.");
            }
        }
    }
    return {};
}

} // namespace switch2::sessions
