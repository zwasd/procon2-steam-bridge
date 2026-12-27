#pragma once

#include "switch2/protocol/input_report.h"
#include "switch2/protocol/motion_calibration.h"

#include <array>
#include <cstdint>
#include <optional>

namespace switch2::core
{

// Rotation from the starting position to the controller's current one: W, then X, Y and Z along the
// controller's own axes.
struct Orientation
{
    double w{1.0};
    double x{};
    double y{};
    double z{};
};

struct MotionState
{
    bool isPresent{};
    std::uint32_t ticks{}; // Counts steps of 1.25 ms, and wraps.
    Orientation orientation;
    std::array<std::int16_t, 3> acceleration{}; // X, Y, Z, as the controller sent it.
    std::array<std::int16_t, 3> rotation{};     // The same scale, with the offset removed.
};

// Adds up the turning speed to find which way the controller faces. It has no fixed reference, so
// the result drifts slowly; only its changes are reliable. The sensor's offset changes between
// sessions, so it is measured again whenever the controller lies still.
class MotionTracker
{
  public:
    static constexpr std::uint32_t kTickMicroseconds = 1250;

    void Add(const protocol::MotionSample& sample);
    // The offset to use until the controller has been still for the first time.
    void SetRotationOffset(const protocol::RotationOffset& offset);
    // Call before samples from a new connection. The orientation is kept, so it does not jump.
    void Restart();

    [[nodiscard]] const MotionState& State() const;

  private:
    // The samples since the controller last moved.
    struct StillPeriod
    {
        std::uint32_t startMicroseconds{};
        std::uint32_t count{};
        std::array<std::int16_t, 6> lowest{}; // Acceleration, then rotation.
        std::array<std::int16_t, 6> highest{};
        std::array<double, 3> rotationSum{};
    };

    void MeasureOffset(const protocol::MotionSample& sample);

    MotionState state_;
    StillPeriod still_;
    protocol::RotationOffset offset_{};
    std::optional<protocol::MotionSample> previous_;
    std::uint32_t remainderMicroseconds_{};
};

} // namespace switch2::core
