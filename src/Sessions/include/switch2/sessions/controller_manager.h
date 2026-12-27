#pragma once

#include "switch2/sessions/controller_list.h"
#include "switch2/sessions/session_status.h"
#include "switch2/sessions/wanted_controllers.h"

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace switch2::sessions
{

// Tells the user something outside this program's window, if it has one.
using Notify = std::function<void(const std::string& title, const std::string& text)>;

// Finds, connects and remembers controllers, for the tray icon. Call everything from one thread.
class ControllerManager
{
  public:
    // Starts searching. The error is a message for the user, such as that usbip-win2 is missing.
    [[nodiscard]] static std::expected<std::unique_ptr<ControllerManager>, std::string> Start(
        Notify notify);
    // Disconnects every controller, and waits until that is done.
    ~ControllerManager();
    ControllerManager(const ControllerManager&) = delete;
    ControllerManager& operator=(const ControllerManager&) = delete;
    ControllerManager(ControllerManager&&) = delete;
    ControllerManager& operator=(ControllerManager&&) = delete;

    // Call this often. Notices what the controllers did.
    void Update();

    // `number` is a controller's place in the list, from 1 to kMaximumControllers.
    void Toggle(unsigned number); // Connects or disconnects.
    void Delete(unsigned number);
    void ToggleSound(unsigned number); // Remembers it for this controller.
    // Of the headphones. Remembers it for this controller.
    void SetVolume(unsigned number, unsigned volume);
    // Empty for none. Remembers it for this controller. False if another one is called that.
    [[nodiscard]] bool Rename(unsigned number, std::string_view name);
    void ToggleSearch(); // Stopping it also stops waiting for controllers.
    // Whether the user can see the list, as at first. See WantedControllers.
    void SetWatched(bool watched);

    // Something new to tell the user, or empty. Each message is returned once.
    [[nodiscard]] std::string TakeMessage();

    struct Overview
    {
        std::vector<ControllerView> controllers;
        bool bluetoothOff{}; // By the user, in Windows. `problem` says it too.
        std::string problem; // With Bluetooth. Empty if there is none.
        SearchState search{SearchState::Automatic};
        unsigned maximumVolume{};
    };
    [[nodiscard]] Overview View() const;

  private:
    struct Impl;
    explicit ControllerManager(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace switch2::sessions
