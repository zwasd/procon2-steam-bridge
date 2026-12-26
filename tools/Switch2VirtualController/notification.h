#pragma once

#include <windows.h>

#include <span>
#include <string_view>

namespace switch2::emulation
{

// Shortens the text if it is too long for one of Windows' fixed-size fields.
void CopyText(std::string_view text, std::span<wchar_t> target);

// Shows Windows notifications. They need an icon next to the clock, which appears with the first
// one and stays until this object is destroyed.
class Notifier
{
  public:
    Notifier() = default;
    ~Notifier();
    Notifier(const Notifier&) = delete;
    Notifier& operator=(const Notifier&) = delete;
    Notifier(Notifier&&) = delete;
    Notifier& operator=(Notifier&&) = delete;

    // The text is shortened if it is too long. False if Windows refused. Windows may also hide it
    // without saying so, for example during a full-screen game.
    bool Show(std::string_view title, std::string_view text);

  private:
    HWND window_{}; // Never visible. An icon must belong to a window.
};

} // namespace switch2::emulation
