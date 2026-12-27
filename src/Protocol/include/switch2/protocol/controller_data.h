#pragma once

#include "switch2/protocol/command.h"
#include "switch2/protocol/memory_map.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace switch2::protocol
{

inline constexpr std::size_t kMemoryBlockSize = 0x40;
using MemoryBlock = std::array<std::byte, kMemoryBlockSize>;

// What a USB host reads when it opens the controller: serial number and colours, motion
// calibration, stick calibration, and the user's own calibration.
inline constexpr std::array<std::uint32_t, 8> kHostMemoryAddresses{kIdentityAddress,
                                                                   kRotationCalibrationAddress,
                                                                   kLeftStickCalibrationAddress,
                                                                   kRightStickCalibrationAddress,
                                                                   kAccelerationCalibrationAddress,
                                                                   0x13140,
                                                                   0x1FC040,
                                                                   0x1FC080};

// The real controller's own answers, so that a virtual one can give the same. This includes its
// serial number: do not log it.
struct ControllerData
{
    // In the order of kHostMemoryAddresses. Empty where the controller gave no answer.
    std::array<std::optional<MemoryBlock>, kHostMemoryAddresses.size()> memory;
    std::vector<std::byte> firmware; // Empty if unknown.

    // Nothing if the block is unknown.
    [[nodiscard]] std::optional<MemoryBlock> BlockAt(std::uint32_t address) const;
};

// `index` is a position in kHostMemoryAddresses. These commands change nothing on the controller.
[[nodiscard]] ReadCommand MakeReadHostMemory(std::size_t index);
[[nodiscard]] std::optional<MemoryBlock> ParseHostMemoryReply(std::size_t index,
                                                              std::span<const std::byte> reply);

using ShortCommand = std::array<std::byte, 8>;
[[nodiscard]] ShortCommand MakeReadFirmware();
// Nothing if the reply has no data or more than a real one could have.
[[nodiscard]] std::optional<std::vector<std::byte>> ParseFirmwareReply(
    std::span<const std::byte> reply);
// The version as people write it, such as 2.1.4. `firmware` is what ParseFirmwareReply returned.
[[nodiscard]] std::optional<std::string> FormatFirmwareVersion(std::span<const std::byte> firmware);

} // namespace switch2::protocol
