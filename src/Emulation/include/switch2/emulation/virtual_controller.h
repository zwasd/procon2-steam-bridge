#pragma once

#include "switch2/core/controller_state.h"
#include "switch2/core/raw_input_queue.h"
#include "switch2/emulation/command_responder.h"
#include "switch2/emulation/stick_scaling.h"
#include "switch2/protocol/controller_data.h"
#include "switch2/protocol/input_report.h"
#include "switch2/protocol/rumble.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace switch2::emulation
{

struct SetupPacket
{
    std::uint8_t requestType{};
    std::uint8_t request{};
    std::uint16_t value{};
    std::uint16_t index{};
    std::uint16_t length{};
};

// A Pro Controller 2 as a USB host sees it. An empty result means that the device refuses
// ("stalls") the transfer.
class VirtualController
{
  public:
    // `number` gives each controller on the same PC its own serial number. The first is 1.
    explicit VirtualController(unsigned number = 1) : number_(number), responder_({}, number) {}

    // Returns the data for a request that reads, and nothing for one that writes.
    [[nodiscard]] std::optional<std::vector<std::byte>> HandleControl(
        const SetupPacket& setup, std::span<const std::byte> data);
    // Returns false for an endpoint that does not exist.
    [[nodiscard]] bool HandleOut(std::uint8_t endpoint, std::span<const std::byte> data);

    // Up to `maximumSize` bytes of a command reply, or nothing if none is waiting.
    [[nodiscard]] std::optional<std::vector<std::byte>> TakeCommandReply(std::size_t maximumSize);
    // The next input report, or nothing until the host has asked for input.
    [[nodiscard]] std::optional<std::vector<std::byte>> NextInputReport();

    // The newest vibration the host asked for, once.
    [[nodiscard]] std::optional<protocol::Rumble> TakeRumble();

    // Answers reads with a real controller's data. Its reports can then be forwarded unchanged,
    // because the host reads the calibration that belongs to them.
    void UseControllerData(std::shared_ptr<const protocol::ControllerData> data);
    // The next input report is this one, if it is the kind that the host selected.
    void Forward(core::RawInput report);
    // Shows a controller that nobody is touching.
    void SetResting();
    void SetState(const core::ControllerState& state);

    // What the host chose. The lights are empty until it has set them.
    [[nodiscard]] protocol::InputReportKind SelectedReport() const;
    [[nodiscard]] std::optional<std::uint8_t> PlayerLights() const;

    // Messages about what the host did, for diagnosis.
    [[nodiscard]] std::vector<std::string> TakeMessages();

  private:
    static constexpr core::ControllerState kResting{
        .input = {.leftStick = {.x = kStickCentre, .y = kStickCentre},
                  .rightStick = {.x = kStickCentre, .y = kStickCentre},
                  .batteryMillivolts = 4000},
        .motion = {}};

    [[nodiscard]] std::optional<std::vector<std::byte>> HandleStandard(const SetupPacket& setup);
    [[nodiscard]] std::optional<std::vector<std::byte>> GetDescriptor(
        const SetupPacket& setup) const;
    [[nodiscard]] std::vector<std::byte> NextMotionPacket();
    void HandleRumble(std::span<const std::byte> report);
    void HandleCommand(std::span<const std::byte> command);
    void Reset();
    void Report(std::string message);

    unsigned number_;
    CommandResponder responder_;
    core::ControllerState state_{kResting};
    core::ControllerState resting_{kResting};
    std::optional<core::RawInput> forwarded_;
    std::optional<std::uint32_t> lastMotionTicks_;
    std::deque<std::vector<std::byte>> replies_; // One entry for each USB packet.
    std::vector<std::string> messages_;
    std::uint8_t configuration_{};
    std::uint8_t counter_{};
    std::optional<protocol::Rumble> rumble_;
    bool rumbleSeen_{};
    bool unknownRumbleSeen_{};
};

} // namespace switch2::emulation
