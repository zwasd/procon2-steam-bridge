#include "tray_picture.h"

#include "tray_menu.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace switch2::emulation
{
namespace
{

// Clear on both a light and a dark taskbar.
std::uint32_t ToRgb(TrayColour colour)
{
    switch (colour)
    {
    case TrayColour::Amber:
        return 0xE69500;
    case TrayColour::Green:
        return 0x28AA46;
    case TrayColour::Red:
        return 0xDC3232;
    case TrayColour::Grey:
        break;
    }
    return 0x8C8C8C;
}

bool IsInCircle(float x, float y, float centreX, float centreY, float radius)
{
    return std::hypot(x - centreX, y - centreY) <= radius;
}

// The picture is one unit wide and high.
bool IsInController(float x, float y)
{
    // The left half mirrors the right one, except for the holes.
    const float side = std::abs(x - 0.5F);
    const bool isBody =
        IsInCircle(side, y, std::min(side, 0.24F), std::clamp(y, 0.40F, 0.48F), 0.22F);
    const bool isGrip = IsInCircle(side, y, 0.33F, 0.66F, 0.16F);
    if (!isBody && !isGrip)
    {
        return false;
    }
    const float crossX = std::abs(x - 0.28F);
    const float crossY = std::abs(y - 0.44F);
    const bool isCross = std::min(crossX, crossY) <= 0.04F && std::max(crossX, crossY) <= 0.12F;
    return !isCross && !IsInCircle(x, y, 0.72F, 0.44F, 0.09F);
}

} // namespace

std::vector<std::uint32_t> DrawTrayPicture(TrayColour colour, unsigned size)
{
    constexpr unsigned kSteps = 4; // Samples per pixel in each direction, for smooth edges.
    constexpr unsigned kOpaque = 255;
    const auto position = [size](unsigned pixel, unsigned step) {
        return (static_cast<float>((pixel * kSteps) + step) + 0.5F) /
               static_cast<float>(size * kSteps);
    };
    std::vector<std::uint32_t> pixels;
    for (unsigned index = 0; index < size * size; ++index)
    {
        unsigned covered = 0;
        for (unsigned sample = 0; sample < kSteps * kSteps; ++sample)
        {
            covered += IsInController(position(index % size, sample % kSteps),
                                      position(index / size, sample / kSteps))
                           ? 1U
                           : 0U;
        }
        const std::uint32_t alpha = covered * kOpaque / (kSteps * kSteps);
        pixels.push_back((alpha << 24U) | ToRgb(colour));
    }
    return pixels;
}

} // namespace switch2::emulation
