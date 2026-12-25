#include "switch2/emulation/stick_scaling.h"

#include <algorithm>

namespace switch2::emulation
{
namespace
{

constexpr int kHighestPosition = 0xFFF;

std::uint16_t ScaleAxis(std::uint16_t value, const protocol::AxisCalibration& axis)
{
    const int distance = static_cast<int>(value) - static_cast<int>(axis.centre);
    const int range = distance < 0 ? axis.rangeBelow : axis.rangeAbove;
    if (range == 0)
    {
        return value;
    }
    return static_cast<std::uint16_t>(
        std::clamp(kStickCentre + (distance * kStickRange / range), 0, kHighestPosition));
}

} // namespace

protocol::StickPosition ScaleStick(protocol::StickPosition position,
                                   const protocol::StickCalibration& calibration)
{
    return {.x = ScaleAxis(position.x, calibration.x), .y = ScaleAxis(position.y, calibration.y)};
}

} // namespace switch2::emulation
