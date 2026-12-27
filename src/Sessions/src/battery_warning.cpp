#include "switch2/sessions/battery_warning.h"

#include "switch2/protocol/input_report.h"

#include <optional>

namespace switch2::sessions
{
namespace
{

constexpr unsigned kLowLevel = 1; // About a tenth.
// A level that goes back and forth between two values must not repeat the warning.
constexpr unsigned kRecoveredLevel = kLowLevel + 2;

} // namespace

unsigned BatteryPercent(const protocol::PowerState& power)
{
    constexpr unsigned kFull = protocol::PowerState::kFullLevel;
    return ((power.level * 100) + (kFull / 2)) / kFull;
}

bool IsBatteryLow(const protocol::PowerState& power)
{
    return power.level <= kLowLevel && !power.charging && !power.externalPower;
}

bool BatteryWarning::Update(const std::optional<protocol::PowerState>& power)
{
    if (!power)
    {
        return false;
    }
    if (!IsBatteryLow(*power))
    {
        if (power->charging || power->externalPower || power->level >= kRecoveredLevel)
        {
            warnedLevel_.reset();
        }
        return false;
    }
    if (warnedLevel_ && power->level >= *warnedLevel_)
    {
        return false;
    }
    warnedLevel_ = power->level;
    return true;
}

} // namespace switch2::sessions
