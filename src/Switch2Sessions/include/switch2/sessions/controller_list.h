#pragma once

#include "switch2/bluetooth/types.h"
#include "switch2/sessions/saved_controllers.h"
#include "switch2/sessions/session_status.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace switch2::sessions
{

enum class Presence : std::uint8_t
{
    Away,            // Or nothing has searched for it.
    LooksForAnother, // Console or PC.
    Ready,
};

// One controller in the list.
struct ControllerView
{
    unsigned number{};
    std::uint64_t address{};
    bool saved{};     // It was connected before.
    std::string name; // Chosen by the user, or empty.
    Presence presence{Presence::Away};
    bool sound{}; // Whether the user wants it, also while it is not connected.
    unsigned volume{};
    std::optional<SessionView> session; // Nothing if it is not in use.
};

enum class RenameResult : std::uint8_t
{
    Unchanged, // Also if the controller is not saved.
    Changed,   // So save the list.
    Taken,     // Another controller is called that, so nothing changed.
};

// What to call it: its name, or "Controller" and its number.
[[nodiscard]] std::string DisplayName(const ControllerView& controller);

// Saved controllers and those seen by a scan, each with a number. A controller keeps its number
// while it is listed, so that a click cannot choose another one by accident.
class ControllerList
{
  public:
    using Clock = std::chrono::steady_clock;

    // A controller that was not seen for this long has stopped asking for a connection.
    static constexpr std::chrono::seconds kReadyTime{5};
    // After this long, the number of a controller that is neither saved nor in use becomes free.
    static constexpr std::chrono::seconds kKeepTime{60};

    explicit ControllerList(std::span<const SavedController> saved = {});

    // Ignores other models, which the virtual controller cannot imitate.
    void Add(const bluetooth::DiscoveredController& controller, Clock::time_point now);

    // The address of the controller with this number, ready or not.
    [[nodiscard]] std::optional<std::uint64_t> AddressOf(unsigned number) const;

    // What a controller in use is doing, or nothing once it is not in use.
    void SetSession(unsigned number, std::optional<SessionView> session);

    // True if this changed what is saved.
    bool Save(unsigned number);
    // The PC's sound through its headphones. Forgotten once it is deleted. True if this changed
    // what is saved.
    bool SetSound(unsigned number, bool sound);
    [[nodiscard]] bool WantsSound(unsigned number) const;
    bool SetVolume(unsigned number, unsigned volume); // The same for its volume.
    [[nodiscard]] unsigned VolumeOf(unsigned number) const;
    // An empty name, or the one it has without, removes it.
    [[nodiscard]] RenameResult SetName(unsigned number, std::string_view name);
    [[nodiscard]] std::string NameOf(unsigned number) const; // The same as DisplayName.
    // For controllers without their own.
    void SetFirstVolume(unsigned volume);
    // Takes it off the list too, once it is not in use. If it is still nearby, it appears again.
    bool Delete(unsigned number);
    [[nodiscard]] std::vector<SavedController> Saved() const;
    // `ownAddress` is this PC's Bluetooth address, or zero if it is unknown.
    [[nodiscard]] std::vector<ControllerView> View(std::uint64_t ownAddress,
                                                   Clock::time_point now) const;

  private:
    struct Entry
    {
        std::uint64_t address{};
        bool saved{};
        bool sound{};
        std::optional<unsigned> volume;
        std::string name;
        bool deleted{};
        std::optional<bluetooth::DiscoveredController> seen;
        Clock::time_point lastSeen;
        std::optional<SessionView> session;
    };
    [[nodiscard]] static Presence PresenceOf(const Entry& entry, std::uint64_t ownAddress,
                                             Clock::time_point now);
    // Null if no controller has this number.
    [[nodiscard]] auto* Find(this auto& self, unsigned number)
    {
        const bool isValid = number >= 1 && number <= self.entries_.size();
        auto* const entry = isValid ? &self.entries_.at(number - 1) : nullptr;
        return entry != nullptr && *entry ? &**entry : nullptr;
    }
    // Makes its number free.
    void Remove(unsigned number)
    {
        entries_.at(number - 1).reset();
    }

    unsigned firstVolume_{};
    std::array<std::optional<Entry>, kMaximumControllers> entries_;
};

} // namespace switch2::sessions
