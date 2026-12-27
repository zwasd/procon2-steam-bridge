#pragma once

#include <winrt/base.h>

namespace switch2::sessions
{

// Lets one thread wake another that waits. A signal is kept until a wait uses it up.
class WakeEvent
{
  public:
    WakeEvent();

    void Signal() const;
    // For Windows' waiting functions. Null if Windows could not create it.
    [[nodiscard]] void* Handle() const
    {
        return handle_.get();
    }

  private:
    winrt::handle handle_;
};

} // namespace switch2::sessions
