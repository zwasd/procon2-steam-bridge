#pragma once

#include "switch2/audio/sound_buffer.h"
#include "switch2/bluetooth/connection.h"
#include "switch2/sessions/controller_link.h"

#include <atomic>
#include <memory>
#include <stop_token>
#include <thread>

namespace switch2::sessions
{

// While this exists, sends the PC's sound to the controller's headphone jack. Create it after
// ControllerCommands::StartSound. Nothing else may send sound to that controller.
class SoundPlayer
{
  public:
    // The connection must outlive this.
    SoundPlayer(bluetooth::ControllerConnection& connection, std::shared_ptr<ControllerLink> link);
    // Fades out and waits about 0.3 s, until the controller has played what it holds.
    ~SoundPlayer() = default;
    SoundPlayer(const SoundPlayer&) = delete;
    SoundPlayer& operator=(const SoundPlayer&) = delete;
    SoundPlayer(SoundPlayer&&) = delete;
    SoundPlayer& operator=(SoundPlayer&&) = delete;

    // It has then told the user why. A lost connection does not count.
    [[nodiscard]] bool HasFailed() const;

  private:
    void Capture(const std::stop_token& stopToken);
    void Send(const std::stop_token& stopToken);

    bluetooth::ControllerConnection* connection_;
    std::shared_ptr<ControllerLink> link_;
    audio::SoundBuffer buffer_;
    std::atomic<bool> failed_;
    std::jthread capture_; // The threads come last, so that they end before what they use.
    std::jthread sender_;
};

} // namespace switch2::sessions
