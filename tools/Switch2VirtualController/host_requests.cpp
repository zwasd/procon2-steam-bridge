#include "host_requests.h"

#include "controller_link.h"

#include "switch2/protocol/rumble.h"

#include <chrono>
#include <cstdint>

namespace switch2::emulation
{

HostRequest HostRequests::Next(const ControllerLink& link,
                               std::chrono::steady_clock::time_point now, bool stopping)
{
    const auto wanted = stopping ? protocol::MakeRumble(0) : link.rumble.Get(now);
    if (const auto report = rumble_.Next(wanted); report)
    {
        return *report;
    }
    // Each stop is sent several times, so this is only true once there is nothing left to send.
    if (stopping)
    {
        return Finished{};
    }
    // The other two wait for the controller, so do them only while it is not vibrating.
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
    return NothingToSend{};
}

} // namespace switch2::emulation
