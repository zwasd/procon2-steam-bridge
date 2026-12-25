#pragma once

#include <winsock2.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <utility>

namespace switch2::emulation
{

inline constexpr SOCKET kNoSocket = INVALID_SOCKET;

class Socket
{
  public:
    explicit Socket(SOCKET handle) : handle_(handle) {}
    ~Socket()
    {
        if (IsValid())
        {
            closesocket(handle_);
        }
    }
    Socket(Socket&& other) noexcept : handle_(std::exchange(other.handle_, kNoSocket)) {}
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    Socket& operator=(Socket&&) = delete;

    [[nodiscard]] bool IsValid() const
    {
        return handle_ != kNoSocket;
    }
    [[nodiscard]] SOCKET Get() const
    {
        return handle_;
    }

    // True if there is something to read, or the other side has gone.
    [[nodiscard]] bool WaitForInput(std::chrono::milliseconds timeout) const;

    [[nodiscard]] bool SendAll(std::span<const std::byte> data) const;
    // Returns the part of `buffer` that was filled. Empty if the other side has gone.
    [[nodiscard]] std::span<const std::byte> Receive(std::span<char> buffer) const;
    // Makes a client's connection fast, and keeps one that stops reading from blocking forever.
    // False if Windows refused either. The connection still works then.
    [[nodiscard]] bool PrepareForSession() const;

  private:
    SOCKET handle_;
};

class Winsock
{
  public:
    Winsock() : error_(WSAStartup(MAKEWORD(2, 2), &data_)) {}
    ~Winsock()
    {
        if (IsReady())
        {
            WSACleanup();
        }
    }
    Winsock(const Winsock&) = delete;
    Winsock& operator=(const Winsock&) = delete;
    Winsock(Winsock&&) = delete;
    Winsock& operator=(Winsock&&) = delete;

    [[nodiscard]] bool IsReady() const
    {
        return error_ == 0;
    }

  private:
    WSADATA data_{};
    int error_;
};

// Accepts connections from this PC only.
[[nodiscard]] std::expected<Socket, std::string> Listen(std::uint16_t port);

} // namespace switch2::emulation
