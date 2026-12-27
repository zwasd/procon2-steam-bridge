#pragma once

#include "switch2/emulation/virtual_controller.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <span>
#include <string_view>
#include <vector>

namespace switch2::emulation
{

// The name a USB/IP client uses to attach the controller.
inline constexpr std::string_view kBusId = "1-1";

// One client connection, speaking USB/IP 1.1.1 as described in the Linux kernel documentation.
// It takes and returns bytes, and does no networking of its own.
class UsbipSession
{
  public:
    // `number` gives each controller on the same PC its own serial number. The first is 1.
    explicit UsbipSession(unsigned number = 1) : controller_(number) {}

    // Returns the bytes to send back. Input may arrive in pieces of any size.
    [[nodiscard]] std::vector<std::byte> Receive(std::span<const std::byte> data);
    // Sends at most one input report. Call this once per polling interval.
    [[nodiscard]] std::vector<std::byte> Tick();

    // True once the connection must be closed.
    [[nodiscard]] bool IsFinished() const;
    [[nodiscard]] bool IsAttached() const;
    [[nodiscard]] VirtualController& Controller();

  private:
    enum class Phase : std::uint8_t
    {
        Handshake,
        Attached,
        Finished,
    };
    struct UrbHeader; // A request to transfer data.
    // A read that is waiting for data.
    struct PendingRead
    {
        std::uint32_t sequence{};
        std::uint32_t length{};
    };

    // Each returns the number of bytes used, or zero if more are needed.
    std::size_t HandleHandshake(std::span<const std::byte> input, std::vector<std::byte>& output);
    std::size_t HandleUrb(std::span<const std::byte> input, std::vector<std::byte>& output);

    void Submit(const UrbHeader& urb, std::span<const std::byte> data,
                std::vector<std::byte>& output);
    void Queue(std::deque<PendingRead>& reads, PendingRead read);
    [[nodiscard]] bool Unlink(std::uint32_t sequence);
    void SendCommandReplies(std::vector<std::byte>& output);

    Phase phase_{Phase::Handshake};
    std::vector<std::byte> input_;
    VirtualController controller_;
    std::deque<PendingRead> inputReads_;
    std::deque<PendingRead> commandReads_;
};

} // namespace switch2::emulation
