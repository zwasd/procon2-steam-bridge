#pragma once

#include "switch2/core/controller_state.h"
#include "switch2/sessions/controller_link.h"

#include <chrono>
#include <cstdint>
#include <functional>

namespace switch2::sessions
{

// Port 3240 is the usual one, but usbipd-win may already be using it.
inline constexpr std::uint16_t kDefaultPort = 3241;

// How to show one virtual controller to the host.
struct SessionSettings
{
    std::uint16_t port{kDefaultPort};
    unsigned number{1}; // Gives each controller its own serial number.
    bool attach{};      // With usbip-win2, while the real controller is connected.
    bool quiet{};       // Print nothing, because the tray shows what happens.
    bool bluetooth{};   // Whether the input comes from a real controller.
    InputMode mode{InputMode::Rebuilt};
    // Made-up input for the time since the host connected, instead of a real controller, if set.
    std::function<core::ControllerState(std::chrono::steady_clock::duration elapsed)> demo;
};

} // namespace switch2::sessions
