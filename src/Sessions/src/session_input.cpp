#include "switch2/sessions/session_input.h"

#include "switch2/emulation/virtual_controller.h"
#include "switch2/sessions/controller_link.h"
#include "switch2/sessions/session_settings.h"

#include <chrono>
#include <utility>
#include <variant>

namespace switch2::sessions
{

bool IsControllerConnected(const SessionSettings& settings, const ControllerLink& link,
                           std::chrono::steady_clock::time_point now)
{
    const auto mode = settings.ControllerMode();
    if (!mode)
    {
        return true;
    }
    if (*mode == InputMode::Rebuilt)
    {
        return link.input.Get(now).has_value();
    }
    // The host reads the controller's data as soon as it attaches, so that must be ready too.
    return link.data.load() != nullptr && !link.reports.IsSilent(now);
}

bool PrepareReport(emulation::VirtualController& controller, const SessionSettings& settings,
                   ControllerLink& link, std::chrono::steady_clock::time_point start,
                   std::chrono::steady_clock::time_point now)
{
    if (const auto* const demo = std::get_if<DemoInput>(&settings.input))
    {
        controller.SetState((*demo)(now - start));
        return true;
    }
    const auto mode = settings.ControllerMode();
    if (!mode)
    {
        return true;
    }
    if (*mode == InputMode::Rebuilt)
    {
        if (const auto state = link.input.Get(now); state)
        {
            controller.SetState(*state);
        }
        else
        {
            controller.SetResting();
        }
        return true;
    }
    if (auto report = link.reports.Take(); report)
    {
        controller.Forward(std::move(*report));
        return true;
    }
    controller.SetResting();
    return link.reports.IsSilent(now);
}

void CopyRequests(emulation::VirtualController& controller, ControllerLink& link,
                  std::chrono::steady_clock::time_point now)
{
    if (const auto wanted = controller.TakeRumble(); wanted)
    {
        link.rumble.Set(*wanted, now);
    }
    link.selectedReport = controller.SelectedReport();
    if (const auto lights = controller.PlayerLights(); lights)
    {
        link.playerLights = *lights;
    }
}

} // namespace switch2::sessions
