#pragma once

#include <cstdint>

namespace switch2::protocol
{

// Places in the controller's memory, published by github.com/ndeadly/switch2_controller_research.
// Each is the start of a 64-byte block.
inline constexpr std::uint32_t kIdentityAddress = 0x13000; // Serial number, product and colours.
inline constexpr std::uint32_t kRotationCalibrationAddress = 0x13040;
inline constexpr std::uint32_t kLeftStickCalibrationAddress = 0x13080;
inline constexpr std::uint32_t kRightStickCalibrationAddress = 0x130C0;
inline constexpr std::uint32_t kAccelerationCalibrationAddress = 0x13100;

} // namespace switch2::protocol
