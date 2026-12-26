#include "require.h"
#include "targets.h"

#include "switch2/core/motion_tracker.h"
#include "switch2/emulation/descriptors.h"
#include "switch2/emulation/motion_packet.h"
#include "switch2/emulation/pro_input_report.h"
#include "switch2/emulation/stick_scaling.h"
#include "switch2/protocol/advertisement.h"
#include "switch2/protocol/input_report.h"
#include "switch2/protocol/stick_calibration.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace switch2::fuzz
{
namespace
{

constexpr std::size_t kReportSize = 63;
constexpr unsigned kHighestPosition = 0xFFF;

void RequireInRange(protocol::StickPosition stick)
{
    Require(stick.x <= kHighestPosition && stick.y <= kHighestPosition, "stick out of range");
}

void RequireUnitLength(const core::Orientation& value)
{
    const double length = std::hypot(std::hypot(value.w, value.x), std::hypot(value.y, value.z));
    // Written this way round, it also refuses values that are not numbers.
    Require(std::abs(length - 1.0) < 1e-6, "orientation is not a rotation");
}

} // namespace

void BluetoothReports(std::span<const std::byte> data)
{
    if (const auto found =
            protocol::ParseControllerAdvertisement(protocol::kNintendoCompanyId, data);
        found)
    {
        Require(protocol::HostAddressOf(*found) >> 48U == 0, "host address is too long");
    }
    static_cast<void>(protocol::ProReportHasMotion(data));
    if (const auto power = protocol::ParsePowerState(data); power)
    {
        Require(power->level <= protocol::PowerState::kFullLevel, "battery level out of range");
    }

    // One report after another, because motion depends on the earlier ones.
    core::MotionTracker tracker;
    std::uint8_t counter = 0;
    for (auto rest = data; !rest.empty(); rest = rest.subspan(std::min(rest.size(), kReportSize)))
    {
        const auto report = rest.first(std::min(rest.size(), kReportSize));
        const auto state = protocol::ParseCommonInputReport(report);
        Require(state.has_value() == (report.size() == kReportSize), "wrong length accepted");
        if (!state)
        {
            break;
        }
        RequireInRange(state->leftStick);
        if (const auto calibration = protocol::ParseStickCalibration(report); calibration)
        {
            RequireInRange(emulation::ScaleStick(state->leftStick, *calibration));
        }

        const std::uint32_t before = tracker.State().ticks;
        tracker.Add(state->motion);
        RequireUnitLength(tracker.State().orientation);
        const auto motion =
            emulation::MakeMotionPacket(tracker.State(), tracker.State().ticks - before);
        const auto features = std::to_integer<std::uint8_t>(report.front());
        Require(emulation::MakeProReport(*state, counter++, features, motion).size() ==
                    emulation::kPacketSize,
                "report 0x09 has the wrong size");
        Require(emulation::MakeCommonReport(*state, features).size() == emulation::kPacketSize,
                "report 0x05 has the wrong size");
    }
}

} // namespace switch2::fuzz
