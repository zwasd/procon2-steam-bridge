#include "switch2/sessions/host_requests.h"

#include "switch2/protocol/rumble.h"
#include "switch2/sessions/controller_link.h"

#include <chrono>
#include <cstdint>

namespace switch2::sessions
{

bool HostRequests::WantsSound(const ControllerLink& link, std::chrono::steady_clock::time_point now)
{
    if (!link.hasHeadphones)
    {
        headphonesSince_.reset();
        return false;
    }
    headphonesSince_ = headphonesSince_.value_or(now);
    return link.wantsSound && now - *headphonesSince_ >= kHeadphonesDelay;
}

HostRequest HostRequests::Next(const ControllerLink& link,
                               std::chrono::steady_clock::time_point now, bool stopping)
{
    const bool wantsSound = WantsSound(link, now) && !stopping;
    const auto wanted = stopping ? protocol::MakeRumble(0) : link.rumble.Get(now);
    if (const auto report = rumble_.Next(wanted); report)
    {
        return *report;
    }
    // Each stop is sent several times, so this is only true once there is nothing left to send.
    if (playsSound_ && !wantsSound)
    {
        playsSound_ = false;
        return StopSound{};
    }
    if (stopping)
    {
        return Finished{};
    }
    // The rest waits for the controller, so do it only while it is not vibrating.
    if (const std::uint8_t lights = link.playerLights; shownLights_ != lights)
    {
        shownLights_ = lights; // Not tried again if it fails, because it is not important.
        return SetLights{.lights = lights};
    }
    if (const auto kind = link.selectedReport.load(); mode_ == InputMode::Native && kind_ != kind)
    {
        kind_ = kind;
        return SelectReport{.kind = kind};
    }
    if (wantsSound && !playsSound_)
    {
        playsSound_ = true;
        return StartSound{};
    }
    return NothingToSend{};
}

} // namespace switch2::sessions
