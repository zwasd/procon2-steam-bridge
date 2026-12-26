#pragma once

namespace switch2::common
{

// While this exists, waiting programs wake on time. Windows normally wakes them only about every
// 16 ms.
class FineTimer
{
  public:
    FineTimer();
    ~FineTimer();
    FineTimer(const FineTimer&) = delete;
    FineTimer& operator=(const FineTimer&) = delete;
    FineTimer(FineTimer&&) = delete;
    FineTimer& operator=(FineTimer&&) = delete;

  private:
    bool active_;
};

} // namespace switch2::common
