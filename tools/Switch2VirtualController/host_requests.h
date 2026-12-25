#pragma once

#include "controller_link.h"

#include "switch2/core/latest_rumble.h"
#include "switch2/protocol/input_report.h"
#include "switch2/protocol/rumble.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include <variant>

namespace switch2::emulation
{

struct SetLights
{
    std::uint8_t lights{};
};
struct SelectReport
{
    protocol::InputReportKind kind{protocol::InputReportKind::Common};
};
struct NothingToSend
{
};
struct Finished
{
};
using HostRequest =
    std::variant<NothingToSend, protocol::RumbleReport, SetLights, SelectReport, Finished>;

// Decides what to send to the controller next, one thing at a time, from what the host asked for.
class HostRequests
{
  public:
    // `kind` is the report that the controller already sends.
    HostRequests(InputMode mode, protocol::InputReportKind kind) : mode_(mode), kind_(kind) {}

    // Call this once per RumbleSequence::kInterval. Once `stopping`, it only ends the vibration.
    [[nodiscard]] HostRequest Next(const ControllerLink& link,
                                   std::chrono::steady_clock::time_point now, bool stopping);

  private:
    core::RumbleSequence rumble_;
    InputMode mode_;
    protocol::InputReportKind kind_;
    std::optional<std::uint8_t> shownLights_;
};

} // namespace switch2::emulation
