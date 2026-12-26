#include "switch2/sessions/session_input.h"

#include "switch2/core/controller_state.h"
#include "switch2/emulation/stick_scaling.h"
#include "switch2/emulation/virtual_controller.h"
#include "switch2/protocol/input_report.h"
#include "switch2/sessions/controller_link.h"
#include "switch2/sessions/server_options.h"

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <utility>

namespace switch2::sessions
{

core::ControllerState DemoState(std::chrono::steady_clock::duration elapsed)
{
    using enum protocol::Button;
    static constexpr std::array kButtons{A,       B, X,  Y,  Up,        Down,      Left,
                                         Right,   L, R,  Zl, Zr,        Minus,     Plus,
                                         Capture, C, Gl, Gr, LeftStick, RightStick};
    // Home is left out, because it opens Steam's own menus.
    const auto milliseconds =
        std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
    const auto step = static_cast<std::size_t>(milliseconds / 500);
    const bool pressed = milliseconds % 500 < 250;
    const double angle = static_cast<double>(milliseconds % 4000) / 4000.0 * 2.0 * std::numbers::pi;
    const auto position = [](double value) {
        return static_cast<std::uint16_t>(emulation::kStickCentre + std::lround(1400.0 * value));
    };

    protocol::CommonInputReport state;
    state.timestampMilliseconds = static_cast<std::uint32_t>(milliseconds);
    state.buttons = pressed ? std::to_underlying(kButtons.at(step % kButtons.size())) : 0U;
    state.leftStick = {.x = position(std::cos(angle)), .y = position(std::sin(angle))};
    state.rightStick = {.x = position(std::sin(angle)), .y = position(std::cos(angle))};
    state.batteryMillivolts = 4000;
    return {.input = state, .motion = {}};
}

bool IsControllerConnected(const Options& options, const ControllerLink& link,
                           std::chrono::steady_clock::time_point now)
{
    if (!options.bluetooth)
    {
        return true;
    }
    if (options.mode == InputMode::Rebuilt)
    {
        return link.input.Get(now).has_value();
    }
    // The host reads the controller's data as soon as it attaches, so that must be ready too.
    return link.data.load() != nullptr && !link.reports.IsSilent(now);
}

bool PrepareReport(emulation::VirtualController& controller, const Options& options,
                   ControllerLink& link, std::chrono::steady_clock::time_point start,
                   std::chrono::steady_clock::time_point now)
{
    if (options.demo)
    {
        controller.SetState(DemoState(now - start));
        return true;
    }
    if (!options.bluetooth)
    {
        return true;
    }
    if (options.mode == InputMode::Rebuilt)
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
