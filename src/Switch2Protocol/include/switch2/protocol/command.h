#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

namespace switch2::protocol
{

// Bits that choose what the controller includes in its input reports.
inline constexpr std::uint8_t kButtonFeature = 0x01;
inline constexpr std::uint8_t kStickFeature = 0x02;
inline constexpr std::uint8_t kMotionFeature = 0x04;

using FeatureCommand = std::array<std::byte, 12>;
using ReadCommand = std::array<std::byte, 16>;

// Chooses which features MakeEnableFeatures may turn on. It must be sent first.
[[nodiscard]] FeatureCommand MakeSetFeatureMask(std::uint8_t features);
[[nodiscard]] FeatureCommand MakeEnableFeatures(std::uint8_t features);

enum class ReplyError : std::uint8_t
{
    Unrelated, // Not a reply to this command.
    Rejected,
};

// Checks whether `reply` says that the controller accepted `command`.
[[nodiscard]] std::expected<void, ReplyError> CheckReply(std::span<const std::byte> command,
                                                         std::span<const std::byte> reply);

} // namespace switch2::protocol
