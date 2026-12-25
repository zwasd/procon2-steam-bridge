#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace switch2::emulation
{

// Answers the commands that a host sends to the command interface. It knows only published
// commands, and holds only made-up serial and calibration data.
class CommandResponder
{
  public:
    // Empty if the command is malformed or not recognised. A real controller's behaviour in that
    // case is unknown, so callers should report it.
    [[nodiscard]] std::optional<std::vector<std::byte>> Handle(std::span<const std::byte> command);

    [[nodiscard]] bool IsInputStarted() const;
    [[nodiscard]] std::uint8_t SelectedReport() const;
    [[nodiscard]] std::uint8_t EnabledFeatures() const;

  private:
    bool inputStarted_{};
    std::uint8_t selectedReport_{0x09};
    std::uint8_t featureMask_{};
    std::uint8_t enabledFeatures_{};
};

} // namespace switch2::emulation
