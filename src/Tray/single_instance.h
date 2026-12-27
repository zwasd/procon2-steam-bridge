#pragma once

#include <winrt/base.h>

#include <optional>
#include <string_view>
#include <utility>

namespace switch2::tray
{

inline constexpr std::string_view kAlreadyRunning =
    "ProCon2 Steam Bridge is already running; look for its icon next to the clock";

// Held by the tray icon, because two would compete for the same controllers, ports and files.
class SingleInstance
{
  public:
    // Nothing if another copy has it. Windows releases it when that program ends, even in a crash.
    [[nodiscard]] static std::optional<SingleInstance> Acquire();

  private:
    explicit SingleInstance(winrt::handle mutex) : mutex_(std::move(mutex)) {}
    winrt::handle mutex_;
};

} // namespace switch2::tray
