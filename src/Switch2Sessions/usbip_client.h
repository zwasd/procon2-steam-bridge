#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

namespace switch2::emulation
{

// The program that usbip-win2's own installer puts in Program Files. An error if it is not there.
[[nodiscard]] std::expected<std::filesystem::path, std::string> FindUsbipClient();

// Attaches the controller once, without reconnecting by itself. Low-latency mode is what Pad2Link
// uses. It may also avoid a crash in version 0.9.8.1 (issue #209), but nobody has confirmed that.
[[nodiscard]] std::wstring MakeAttachCommand(const std::filesystem::path& client,
                                             std::uint16_t port, std::string_view busId);

// The client program while it runs. This does not stop it when destroyed: it ends by itself.
class AttachProcess
{
  public:
    // The client writes to this program's window only if `showOutput` is set.
    [[nodiscard]] static std::expected<AttachProcess, std::string> Start(std::uint16_t port,
                                                                         std::string_view busId,
                                                                         bool showOutput);
    ~AttachProcess();
    AttachProcess(AttachProcess&& other) noexcept;
    AttachProcess(const AttachProcess&) = delete;
    AttachProcess& operator=(const AttachProcess&) = delete;
    AttachProcess& operator=(AttachProcess&&) = delete;

    // True, once, if the client has just ended with an error.
    [[nodiscard]] bool HasFailed();

  private:
    explicit AttachProcess(void* process);
    void* process_;
};

} // namespace switch2::emulation
