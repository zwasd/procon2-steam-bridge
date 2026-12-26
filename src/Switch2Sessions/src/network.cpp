#include "switch2/sessions/network.h"

#include <ws2tcpip.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

namespace switch2::sessions
{
namespace
{

constexpr DWORD kSendTimeoutMilliseconds = 5000;

std::string LastSocketError(std::string_view action)
{
    return std::string(action) + ": " + std::system_category().message(WSAGetLastError());
}

// Winsock takes most data as untyped characters.
const char* AsChars(const void* data)
{
    return static_cast<const char*>(data);
}

const sockaddr* AsSocketAddress(const void* address)
{
    return static_cast<const sockaddr*>(address);
}

bool WaitUntilWritable(SOCKET socket)
{
    WSAPOLLFD entry{.fd = socket, .events = POLLWRNORM, .revents = 0};
    return WSAPoll(&entry, 1, static_cast<INT>(kSendTimeoutMilliseconds)) > 0;
}

} // namespace

bool Socket::WaitForInput(std::chrono::milliseconds timeout) const
{
    WSAPOLLFD entry{.fd = handle_, .events = POLLRDNORM, .revents = 0};
    return WSAPoll(&entry, 1, static_cast<INT>(timeout.count())) != 0;
}

bool Socket::SendAll(std::span<const std::byte> data) const
{
    while (!data.empty())
    {
        const int sent = send(handle_, AsChars(data.data()), static_cast<int>(data.size()), 0);
        // ClientWait makes sockets non-blocking, so wait here instead.
        if (sent < 0 && WSAGetLastError() == WSAEWOULDBLOCK && WaitUntilWritable(handle_))
        {
            continue;
        }
        if (sent <= 0)
        {
            return false;
        }
        data = data.subspan(static_cast<std::size_t>(sent));
    }
    return true;
}

std::span<const std::byte> Socket::Receive(std::span<char> buffer) const
{
    const int received = recv(handle_, buffer.data(), static_cast<int>(buffer.size()), 0);
    return std::as_bytes(buffer.first(received > 0 ? static_cast<std::size_t>(received) : 0));
}

bool Socket::PrepareForSession() const
{
    const DWORD sendTimeout = kSendTimeoutMilliseconds;
    const BOOL noDelay = TRUE;
    const bool limited = setsockopt(handle_, SOL_SOCKET, SO_SNDTIMEO, AsChars(&sendTimeout),
                                    sizeof(sendTimeout)) == 0;
    const bool fast =
        setsockopt(handle_, IPPROTO_TCP, TCP_NODELAY, AsChars(&noDelay), sizeof(noDelay)) == 0;
    return limited && fast;
}

ClientWait::ClientWait(const Socket& client, void* wake)
    : client_(client), wake_(wake), readable_(CreateEventW(nullptr, FALSE, FALSE, nullptr)),
      ready_(wake_ != nullptr && readable_ != nullptr &&
             WSAEventSelect(client_.Get(), readable_, FD_READ | FD_CLOSE) == 0)
{
}

ClientWait::~ClientWait()
{
    if (ready_)
    {
        WSAEventSelect(client_.Get(), nullptr, 0);
    }
    if (readable_ != nullptr)
    {
        CloseHandle(readable_);
    }
}

bool ClientWait::Wait(std::chrono::milliseconds timeout) const
{
    if (!ready_)
    {
        return client_.WaitForInput(timeout);
    }
    const std::array handles{readable_, wake_};
    WaitForMultipleObjects(static_cast<DWORD>(handles.size()), handles.data(), FALSE,
                           static_cast<DWORD>(timeout.count()));
    // The events only end the wait early. This says what is really there.
    return client_.WaitForInput(std::chrono::milliseconds::zero());
}

std::expected<Socket, std::string> Listen(std::uint16_t port)
{
    Socket listener(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (!listener.IsValid())
    {
        return std::unexpected(LastSocketError("creating a socket"));
    }
    // Stops another program from quietly sharing the port.
    const BOOL exclusive = TRUE;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // Never reachable from the network.
    if (setsockopt(listener.Get(), SOL_SOCKET, SO_EXCLUSIVEADDRUSE, AsChars(&exclusive),
                   sizeof(exclusive)) != 0 ||
        bind(listener.Get(), AsSocketAddress(&address), sizeof(address)) != 0 ||
        listen(listener.Get(), 1) != 0)
    {
        return std::unexpected(LastSocketError("listening on port " + std::to_string(port)));
    }
    return listener;
}

} // namespace switch2::sessions
