#pragma once

#include "switch2/core/latest_rumble.h"
#include "switch2/protocol/input_report.h"
#include "switch2/protocol/rumble.h"
#include "switch2/sessions/controller_link.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include <variant>

namespace switch2::sessions
{

struct SetLights
{
    std::uint8_t lights{};
};
struct SelectReport
{
    protocol::InputReportKind kind{protocol::InputReportKind::Common};
};
struct StartSound
{
};
struct StopSound
{
};
struct NothingToSend
{
};
struct Finished
{
};
using HostRequest = std::variant<NothingToSend, protocol::RumbleReport, SetLights, SelectReport,
                                 StartSound, StopSound, Finished>;

// Decides what to send to the controller next, one thing at a time, from what the host and the user
// asked for.
class HostRequests
{
  public:
    // Sound starts this long after headphones were plugged in, because the plug may still move.
    static constexpr std::chrono::milliseconds kHeadphonesDelay{500};

    // `kind` is the report that the controller already sends.
    HostRequests(InputMode mode, protocol::InputReportKind kind) : mode_(mode), kind_(kind) {}

    // Call this once per RumbleSequence::kInterval. Once `stopping`, it only ends the vibration
    // and the sound.
    [[nodiscard]] HostRequest Next(const ControllerLink& link,
                                   std::chrono::steady_clock::time_point now, bool stopping);

  private:
    [[nodiscard]] bool WantsSound(const ControllerLink& link,
                                  std::chrono::steady_clock::time_point now);

    core::RumbleSequence rumble_;
    InputMode mode_;
    protocol::InputReportKind kind_;
    std::optional<std::uint8_t> shownLights_;
    std::optional<std::chrono::steady_clock::time_point> headphonesSince_;
    bool playsSound_{};
};

} // namespace switch2::sessions
