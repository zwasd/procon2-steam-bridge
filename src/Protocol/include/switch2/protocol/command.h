#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

namespace switch2::protocol
{

// Every command and reply starts with a header of this size. The second byte of a command is always
// kCommandRequest.
inline constexpr std::size_t kCommandHeaderSize = 8;
inline constexpr std::byte kCommandRequest{0x91};

// Bits that choose what the controller includes in its input reports.
inline constexpr std::uint8_t kButtonFeature = 0x01;
inline constexpr std::uint8_t kStickFeature = 0x02;
inline constexpr std::uint8_t kMotionFeature = 0x04;

using FeatureCommand = std::array<std::byte, 12>;
using ReadCommand = std::array<std::byte, 16>;
using LightCommand = std::array<std::byte, 16>;

// Chooses which features MakeEnableFeatures may turn on. It must be sent first.
[[nodiscard]] FeatureCommand MakeSetFeatureMask(std::uint8_t features);
[[nodiscard]] FeatureCommand MakeEnableFeatures(std::uint8_t features);

// Turns on the player lights chosen by the lowest four bits, and the others off.
[[nodiscard]] LightCommand MakeSetPlayerLights(std::uint8_t lights);

enum class ReplyError : std::uint8_t
{
    Unrelated, // Not a reply to this command.
    Rejected,
};

// Checks whether `reply` says that the controller accepted `command`.
[[nodiscard]] std::expected<void, ReplyError> CheckReply(std::span<const std::byte> command,
                                                         std::span<const std::byte> reply);

} // namespace switch2::protocol
