#pragma once

#include <optional>
#include <string_view>

namespace switch2::emulation
{

inline constexpr std::string_view kAlreadyRunning =
    "Switch2Windows is already running; look for another window, or its icon next to the clock";

// Held by the text menu or the tray icon, because two would compete for the same controllers, ports
// and files.
class SingleInstance
{
  public:
    // Nothing if another copy has it. Windows releases it when that program ends, even in a crash.
    [[nodiscard]] static std::optional<SingleInstance> Acquire();
    ~SingleInstance();
    SingleInstance(SingleInstance&& other) noexcept;
    SingleInstance(const SingleInstance&) = delete;
    SingleInstance& operator=(const SingleInstance&) = delete;
    SingleInstance& operator=(SingleInstance&&) = delete;

  private:
    explicit SingleInstance(void* mutex);
    void* mutex_;
};

} // namespace switch2::emulation
