#include "switch2/core/motion_tracker.h"

#include "switch2/protocol/input_report.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace switch2::core
{
namespace
{

// Published scale. Quarter turns with a real controller roughly agree.
constexpr double kRadiansPerSecond = 2000.0 / 32767.0 * std::numbers::pi / 180.0;
// Longer gaps say nothing about how the controller turned meanwhile.
constexpr std::uint32_t kLongestGapMicroseconds = 100'000;
constexpr std::uint32_t kMaximumTicks = 4095;

// In our captures, half a second at rest varied by up to 25 (acceleration) and 6 (rotation) raw
// units, and at least 109 and 125 when held.
constexpr std::uint32_t kStillMicroseconds = 500'000;
constexpr std::uint32_t kStillSamples = 20;
constexpr int kStillAcceleration = 50;
constexpr int kStillRotation = 20;
// About 6 degrees per second. Anything faster is a real, very steady turn.
constexpr double kLargestOffset = 0.1;

Orientation Multiply(const Orientation& a, const Orientation& b)
{
    return {.w = (a.w * b.w) - (a.x * b.x) - (a.y * b.y) - (a.z * b.z),
            .x = (a.w * b.x) + (a.x * b.w) + (a.y * b.z) - (a.z * b.y),
            .y = (a.w * b.y) - (a.x * b.z) + (a.y * b.w) + (a.z * b.x),
            .z = (a.w * b.z) + (a.x * b.y) - (a.y * b.x) + (a.z * b.w)};
}

// Rounding errors would otherwise build up over a long session.
Orientation Normalise(const Orientation& value)
{
    const double length = std::sqrt((value.w * value.w) + (value.x * value.x) +
                                    (value.y * value.y) + (value.z * value.z));
    return {
        .w = value.w / length, .x = value.x / length, .y = value.y / length, .z = value.z / length};
}

Orientation Turn(const std::array<double, 3>& radians)
{
    const double angle = std::hypot(radians[0], radians[1], radians[2]);
    if (angle == 0.0)
    {
        return {};
    }
    const double scale = std::sin(angle / 2.0) / angle;
    return {.w = std::cos(angle / 2.0),
            .x = radians[0] * scale,
            .y = radians[1] * scale,
            .z = radians[2] * scale};
}

} // namespace

void MotionTracker::Add(const protocol::MotionSample& sample)
{
    if (!sample.IsPresent())
    {
        return;
    }
    MeasureOffset(sample);
    state_.isPresent = true;
    state_.acceleration = sample.acceleration;
    for (std::size_t axis = 0; axis < offset_.size(); ++axis)
    {
        const double corrected = sample.rotation.at(axis) - (offset_.at(axis) / kRadiansPerSecond);
        state_.rotation.at(axis) =
            static_cast<std::int16_t>(std::clamp(std::round(corrected), -32768.0, 32767.0));
    }
    if (previous_)
    {
        // Unsigned, so it stays correct when the clock wraps.
        const std::uint32_t elapsed =
            sample.timestampMicroseconds - previous_->timestampMicroseconds;
        if (elapsed <= kLongestGapMicroseconds)
        {
            std::array<double, 3> radians{};
            for (std::size_t axis = 0; axis < radians.size(); ++axis)
            {
                const double average =
                    (previous_->rotation.at(axis) + sample.rotation.at(axis)) / 2.0;
                radians.at(axis) =
                    ((average * kRadiansPerSecond) - offset_.at(axis)) * elapsed / 1'000'000.0;
            }
            state_.orientation = Normalise(Multiply(state_.orientation, Turn(radians)));
            remainderMicroseconds_ += elapsed;
            state_.ticks += remainderMicroseconds_ / kTickMicroseconds;
            remainderMicroseconds_ %= kTickMicroseconds;
        }
        else
        {
            state_.ticks += std::min(elapsed / kTickMicroseconds, kMaximumTicks);
        }
    }
    previous_ = sample;
}

void MotionTracker::MeasureOffset(const protocol::MotionSample& sample)
{
    const auto& a = sample.acceleration;
    const auto& r = sample.rotation;
    const std::array values{a[0], a[1], a[2], r[0], r[1], r[2]};

    bool isStill =
        still_.count > 0 && previous_ &&
        sample.timestampMicroseconds - previous_->timestampMicroseconds <= kLongestGapMicroseconds;
    for (std::size_t i = 0; isStill && i < values.size(); ++i)
    {
        still_.lowest.at(i) = std::min(still_.lowest.at(i), values.at(i));
        still_.highest.at(i) = std::max(still_.highest.at(i), values.at(i));
        const int limit = i < 3 ? kStillAcceleration : kStillRotation;
        isStill = still_.highest.at(i) - still_.lowest.at(i) <= limit;
    }
    if (!isStill)
    {
        still_ = {
            .startMicroseconds = sample.timestampMicroseconds, .lowest = values, .highest = values};
    }
    ++still_.count;
    for (std::size_t axis = 0; axis < r.size(); ++axis)
    {
        still_.rotationSum.at(axis) += r.at(axis);
    }
    if (still_.count < kStillSamples ||
        sample.timestampMicroseconds - still_.startMicroseconds < kStillMicroseconds)
    {
        return;
    }

    protocol::RotationOffset measured{};
    bool isOffset = true;
    for (std::size_t axis = 0; axis < measured.size(); ++axis)
    {
        measured.at(axis) = still_.rotationSum.at(axis) / still_.count * kRadiansPerSecond;
        isOffset = isOffset && std::abs(measured.at(axis)) <= kLargestOffset;
    }
    if (isOffset)
    {
        offset_ = measured;
    }
    still_ = {};
}

void MotionTracker::SetRotationOffset(const protocol::RotationOffset& offset)
{
    offset_ = offset;
}

void MotionTracker::Restart()
{
    previous_.reset();
    still_ = {};
}

const MotionState& MotionTracker::State() const
{
    return state_;
}

} // namespace switch2::core
