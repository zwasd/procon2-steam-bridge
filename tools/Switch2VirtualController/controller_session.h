#pragma once

#include "controller_input.h"
#include "controller_link.h"
#include "network.h"
#include "server_options.h"
#include "session_status.h"

#include <atomic>
#include <cstdint>
#include <expected>
#include <memory>
#include <stop_token>
#include <string>
#include <thread>

namespace switch2::emulation
{

// One controller that the user picked in the menu, from its Bluetooth connection to Steam. Several
// can run at once, because each has its own threads, its own port and its own virtual controller.
class ControllerSession
{
  public:
    // `number` is the controller's place in the menu, which also chooses its port.
    [[nodiscard]] static std::expected<std::unique_ptr<ControllerSession>, std::string> Start(
        unsigned number, std::uint64_t address, ControllerSource source);
    // Stops, and waits until that is done.
    ~ControllerSession();
    ControllerSession(const ControllerSession&) = delete;
    ControllerSession& operator=(const ControllerSession&) = delete;
    ControllerSession(ControllerSession&&) = delete;
    ControllerSession& operator=(ControllerSession&&) = delete;

    // Does not wait. IsFinished says when it is done.
    void Stop();
    [[nodiscard]] bool IsFinished() const;
    [[nodiscard]] SessionView View() const;

    // The PC's sound through the controller's headphone jack. Off at first.
    void SetSound(bool sound);
    // Whether it is on now. It also goes off by itself if it fails.
    [[nodiscard]] bool WantsSound() const;
    void SetVolume(unsigned volume);

  private:
    ControllerSession(const Options& options, Socket listener, ControllerSource source);
    // Runs `work` on a new thread. When it ends, so does the rest.
    template <typename Work> std::jthread Launch(Work work);

    Options options_;
    Socket listener_;
    std::stop_source stop_;
    std::shared_ptr<ControllerLink> link_{std::make_shared<ControllerLink>()};
    std::atomic<int> running_{2};
    std::jthread bluetooth_; // The threads come last, so that they end before what they use.
    std::jthread server_;
};

} // namespace switch2::emulation
