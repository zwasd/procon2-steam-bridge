#pragma once

#include "switch2/bluetooth/types.h"

#include <windows.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>

#include <chrono>
#include <cstddef>
#include <expected>
#include <format>
#include <span>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>

namespace switch2::bluetooth
{

inline BluetoothError ToError(const winrt::hresult_error& error)
{
    const auto code = error.code() == winrt::hresult{E_ACCESSDENIED}
                          ? BluetoothErrorCode::AccessDenied
                          : BluetoothErrorCode::SystemError;
    return {.code = code,
            .detail = std::format("{} (0x{:08X})", winrt::to_string(error.message()),
                                  static_cast<std::uint32_t>(error.code().value))};
}

// Runs `function`, which returns a std::expected, and turns what Windows throws into its error.
template <typename Function> auto CatchErrors(const Function& function) -> decltype(function())
{
    try
    {
        return function();
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(ToError(error));
    }
}

// The bytes stay valid only while `buffer` does.
inline std::span<const std::byte> ToBytes(const winrt::Windows::Storage::Streams::IBuffer& buffer)
{
    if (!buffer)
    {
        return {};
    }
    return std::as_bytes(std::span(buffer.data(), buffer.Length()));
}

// Waits for a Windows asynchronous operation, giving up on timeout or when a stop is requested.
// Must not be called from a UI thread. Throws winrt::hresult_error if the operation itself fails.
template <typename Operation>
auto Await(const Operation& operation, std::chrono::milliseconds timeout, std::string what,
           const std::stop_token& stopToken = {})
    -> std::expected<decltype(operation.GetResults()), BluetoothError>
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (operation.Status() == winrt::Windows::Foundation::AsyncStatus::Started)
    {
        const bool stopped = stopToken.stop_requested();
        if (stopped || std::chrono::steady_clock::now() >= deadline)
        {
            operation.Cancel();
            return std::unexpected(BluetoothError{.code = stopped ? BluetoothErrorCode::Stopped
                                                                  : BluetoothErrorCode::Timeout,
                                                  .detail = std::move(what)});
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return operation.GetResults();
}

} // namespace switch2::bluetooth
