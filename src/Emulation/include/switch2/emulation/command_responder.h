#pragma once

#include "switch2/protocol/controller_data.h"
#include "switch2/protocol/input_report.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace switch2::emulation
{

// Answers the commands that a host sends to the command interface. It knows only published
// commands, and never passes one on to a real controller.
class CommandResponder
{
  public:
    // Without data from a real controller, it uses a made-up calibration, and a made-up serial
    // number that ends in `number`.
    explicit CommandResponder(std::shared_ptr<const protocol::ControllerData> data = {},
                              unsigned number = 1);

    // Empty if the command is malformed or not recognised. A real controller's behaviour in that
    // case is unknown, so callers should report it.
    [[nodiscard]] std::optional<std::vector<std::byte>> Handle(std::span<const std::byte> command);

    // For a well-formed command that Handle does not recognise. Hosts may wait for a reply, so this
    // only says that the command arrived, as Pad2Link does. Empty for commands that would change
    // memory, firmware or pairing, because nothing was changed.
    [[nodiscard]] static std::optional<std::vector<std::byte>> AcknowledgeUnknown(
        std::span<const std::byte> command);

    // Forgets what the host chose.
    void Reset();

    [[nodiscard]] bool IsInputStarted() const;
    [[nodiscard]] protocol::InputReportKind SelectedReport() const;
    [[nodiscard]] std::uint8_t EnabledFeatures() const;
    // Empty until the host has set the player lights.
    [[nodiscard]] std::optional<std::uint8_t> PlayerLights() const;

  private:
    // These take the data after the command header, and return false if it is malformed.
    [[nodiscard]] bool SelectReport(std::span<const std::byte> data);
    [[nodiscard]] bool ChangeFeatures(std::uint8_t subcommand, std::span<const std::byte> data);

    std::shared_ptr<const protocol::ControllerData> data_;
    unsigned number_;
    bool inputStarted_{};
    protocol::InputReportKind selectedReport_{protocol::InputReportKind::ProController};
    std::uint8_t featureMask_{};
    std::uint8_t enabledFeatures_{};
    std::optional<std::uint8_t> playerLights_;
};

} // namespace switch2::emulation
