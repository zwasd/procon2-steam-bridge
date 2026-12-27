#include "controller_text.h"

#include "tray_menu.h"

#include "switch2/bluetooth/types.h"
#include "switch2/sessions/battery_warning.h"
#include "switch2/sessions/controller_list.h"
#include "switch2/sessions/session_status.h"

#include <string>
#include <string_view>

namespace switch2::tray
{

bool IsConnected(const sessions::ControllerView& controller)
{
    return controller.session && controller.session->state == sessions::SessionState::Connected &&
           !controller.session->stopping;
}

bool WantsSound(const sessions::ControllerView& controller)
{
    // While connected it goes off by itself if it fails.
    return controller.session && IsConnected(controller)
               ? controller.session->sound != sessions::SoundState::Off
               : controller.sound;
}

bool HasLowBattery(const sessions::ControllerView& controller)
{
    const auto& session = controller.session;
    return session && IsConnected(controller) && session->power &&
           sessions::IsBatteryLow(*session->power);
}

std::string_view DescribeState(const sessions::ControllerView& controller)
{
    if (!controller.session)
    {
        switch (controller.presence)
        {
        case sessions::Presence::Ready:
            return "ready";
        case sessions::Presence::LooksForAnother:
            return "looking for another console or PC";
        case sessions::Presence::Away:
            break;
        }
        return "not connected";
    }
    if (controller.session->stopping)
    {
        return "disconnecting";
    }
    switch (controller.session->state)
    {
    case sessions::SessionState::Connected:
        return controller.session->attached ? "connected" : "connected, but not in Steam yet";
    case sessions::SessionState::Connecting:
        return "connecting";
    case sessions::SessionState::Waiting:
        break;
    }
    return "waiting: hold its sync button";
}

bool IsWaiting(const sessions::ControllerView& controller)
{
    return controller.session && !controller.session->stopping &&
           controller.session->state == sessions::SessionState::Waiting;
}

std::string AddressTextOf(const sessions::ControllerView& controller)
{
    return bluetooth::FormatAddress(controller.address, bluetooth::AddressDisplay::Full);
}

std::string_view StopLabel(const sessions::ControllerView& controller)
{
    return IsWaiting(controller) ? "Stop waiting" : "Disconnect";
}

TrayCommand CommandFor(TrayAction action, const sessions::ControllerView& controller)
{
    return {.action = action, .number = controller.number, .address = controller.address};
}

} // namespace switch2::tray
