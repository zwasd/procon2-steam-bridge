#pragma once

#include "switch2/core/controller_state.h"
#include "switch2/sessions/controller_link.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <variant>

namespace switch2::sessions
{

// Port 3240 is the usual one, but usbipd-win may already be using it.
inline constexpr std::uint16_t kDefaultPort = 3241;

struct NoInput // The virtual controller only rests.
{
};
// Made-up input for the time since the host connected.
using DemoInput = std::function<core::ControllerState(std::chrono::steady_clock::duration elapsed)>;
// Where the input comes from. An InputMode stands for a real controller.
using InputSource = std::variant<NoInput, DemoInput, InputMode>;

// How to show one virtual controller to the host.
struct SessionSettings
{
    std::uint16_t port{kDefaultPort};
    unsigned number{1}; // Gives each controller its own serial number.
    bool attach{};      // With usbip-win2, while the real controller is connected.
    bool quiet{};       // Print nothing, because the tray shows what happens.
    InputSource input;

    // Nothing if no real controller is used.
    [[nodiscard]] std::optional<InputMode> ControllerMode() const
    {
        const auto* const mode = std::get_if<InputMode>(&input);
        return mode != nullptr ? std::optional(*mode) : std::nullopt;
    }
};

} // namespace switch2::sessions
