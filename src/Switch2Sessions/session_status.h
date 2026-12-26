#pragma once

#include "switch2/protocol/input_report.h"

#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace switch2::emulation
{

enum class SessionState : std::uint8_t
{
    Waiting, // For the user to make the controller connect.
    Connecting,
    Connected,
};

enum class SoundState : std::uint8_t
{
    Off,
    NeedsHeadphones,
    On,
};

struct SessionView
{
    SessionState state{SessionState::Waiting};
    bool attached{}; // Windows has the virtual controller.
    bool stopping{};
    std::string problem; // The latest one, or empty.
    SoundState sound{SoundState::Off};

    // What the controller said since it connected.
    std::string firmware; // Empty if unknown.
    unsigned batteryMillivolts{};
    std::optional<protocol::PowerState> power;
    unsigned reportsPerSecond{};
    // Measured over the last second. Zero if unknown.
    std::chrono::microseconds longestGap{};   // Between two reports from the controller.
    std::chrono::microseconds averageDelay{}; // From the controller's report to ours.
};

// What one controller is doing. The threads that serve it write this, and the tray shows it.
// The command line program prints the messages instead.
class SessionStatus
{
  public:
    // Call this before the threads start.
    void PrintMessages();

    using Clock = std::chrono::steady_clock;
    static constexpr std::chrono::seconds kInputInterval{10};

    // A new attempt to connect forgets the last problem and what the controller said.
    void SetState(SessionState state);
    void SetAttached(bool attached);
    void SetFirmware(std::string_view version);
    void SetPower(const protocol::PowerState& power);
    // Call this for every input report.
    void CountReport(unsigned batteryMillivolts, Clock::time_point now);

    // Call this whenever new input was passed on, with how long it had waited.
    void CountDelay(Clock::duration delay);

    // The tray leaves this out.
    void Inform(std::string_view message) const;
    // Prints the latest measurements, at most once every kInputInterval.
    void InformAboutInput(Clock::time_point now);
    void Warn(std::string_view problem);
    // Why the connection ended or could not be made.
    void Report(std::string_view problem);

    [[nodiscard]] SessionView View() const;

  private:
    void Keep(std::string_view problem);
    void StartCounting(Clock::time_point now);

    bool print_{};
    mutable std::mutex mutex_;
    SessionView view_;
    // For the reports in the current second.
    unsigned reports_{};
    Clock::time_point countingSince_;
    Clock::time_point lastReport_;
    Clock::duration longestGap_{};
    Clock::duration totalDelay_{};
    unsigned delays_{};
    Clock::time_point nextInput_;
};

} // namespace switch2::emulation
