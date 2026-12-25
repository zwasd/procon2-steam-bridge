#pragma once

#include "switch2/bluetooth/types.h"

#include <windows.h>

#include <winrt/Windows.Foundation.h>

#include <chrono>
#include <expected>
#include <format>
#include <string>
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

// Waits for a Windows asynchronous operation. Must not be called from a UI thread.
// Throws winrt::hresult_error if the operation itself fails.
template <typename Operation>
auto Await(const Operation& operation, std::chrono::seconds timeout, std::string what)
    -> std::expected<decltype(operation.GetResults()), BluetoothError>
{
    if (operation.wait_for(timeout) == winrt::Windows::Foundation::AsyncStatus::Started)
    {
        operation.Cancel();
        return std::unexpected(
            BluetoothError{.code = BluetoothErrorCode::Timeout, .detail = std::move(what)});
    }
    return operation.GetResults();
}

} // namespace switch2::bluetooth
