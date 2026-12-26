#pragma once

namespace switch2::emulation
{

// Lets one thread wake another that waits. A signal is kept until a wait uses it up.
class WakeEvent
{
  public:
    WakeEvent();
    ~WakeEvent();
    WakeEvent(const WakeEvent&) = delete;
    WakeEvent& operator=(const WakeEvent&) = delete;
    WakeEvent(WakeEvent&&) = delete;
    WakeEvent& operator=(WakeEvent&&) = delete;

    void Signal() const;
    // For Windows' waiting functions. Null if Windows could not create it.
    [[nodiscard]] void* Handle() const
    {
        return handle_;
    }

  private:
    void* handle_;
};

} // namespace switch2::emulation
