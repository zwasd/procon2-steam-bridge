#include "switch2/bluetooth/scanner.h"

#include "winrt_support.h"

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/advertisement.h"

#include <winrt/Windows.Devices.Bluetooth.Advertisement.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Radios.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.Streams.h>

#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <stop_token>
#include <thread>
#include <utility>
#include <vector>

namespace switch2::bluetooth
{
namespace
{

namespace wdb = winrt::Windows::Devices::Bluetooth;
namespace wda = winrt::Windows::Devices::Bluetooth::Advertisement;

struct ScanState
{
    std::mutex mutex;
    std::map<std::uint64_t, DiscoveredController> found;
    bool truncated{};
    ScanOptions options;
    std::optional<std::chrono::steady_clock::time_point> readySince;
};

std::expected<void, BluetoothError> CheckAdapter()
{
    using namespace std::chrono_literals;

    const auto adapter = Await(wdb::BluetoothAdapter::GetDefaultAsync(), 5s, "finding the adapter");
    if (!adapter)
    {
        return std::unexpected(adapter.error());
    }
    if (!*adapter || !adapter->IsLowEnergySupported() || !adapter->IsCentralRoleSupported())
    {
        return std::unexpected(BluetoothError{.code = BluetoothErrorCode::AdapterUnavailable,
                                              .detail = "no Bluetooth LE adapter was found"});
    }
    const auto radio = Await(adapter->GetRadioAsync(), 5s, "checking the radio");
    if (!radio)
    {
        return std::unexpected(radio.error());
    }
    if (*radio && radio->State() != winrt::Windows::Devices::Radios::RadioState::On)
    {
        return std::unexpected(BluetoothError{.code = BluetoothErrorCode::TurnedOff,
                                              .detail = "turn it on in Windows"});
    }
    return {};
}

void HandleAdvertisement(ScanState& state,
                         const wda::BluetoothLEAdvertisementReceivedEventArgs& arguments)
{
    const auto sections =
        arguments.Advertisement().GetManufacturerDataByCompanyId(protocol::kNintendoCompanyId);
    for (const auto& section : sections)
    {
        const auto buffer = section.Data();
        const auto parsed =
            protocol::ParseControllerAdvertisement(section.CompanyId(), ToBytes(buffer));
        if (!parsed)
        {
            continue;
        }
        const std::scoped_lock lock(state.mutex);
        if (state.found.size() >= kMaximumScanResults &&
            !state.found.contains(arguments.BluetoothAddress()))
        {
            state.truncated = true;
            continue;
        }
        const DiscoveredController controller{.address = arguments.BluetoothAddress(),
                                              .isRandomAddress = arguments.BluetoothAddressType() ==
                                                                 wdb::BluetoothAddressType::Random,
                                              .signalStrengthDbm =
                                                  arguments.RawSignalStrengthInDBm(),
                                              .advertisement = *parsed};
        state.found.insert_or_assign(controller.address, controller);
        if (state.options.onAdvertisement && state.options.onAdvertisement(controller) &&
            !state.readySince)
        {
            state.readySince = std::chrono::steady_clock::now();
        }
    }
}

bool IsFinished(ScanState& state)
{
    const std::scoped_lock lock(state.mutex);
    return state.readySince &&
           std::chrono::steady_clock::now() - *state.readySince >= state.options.settleTime;
}

} // namespace

std::expected<std::uint64_t, BluetoothError> AdapterAddress()
{
    using namespace std::chrono_literals;
    try
    {
        const auto adapter =
            Await(wdb::BluetoothAdapter::GetDefaultAsync(), 5s, "finding the adapter");
        if (!adapter)
        {
            return std::unexpected(adapter.error());
        }
        if (!*adapter || adapter->BluetoothAddress() == 0)
        {
            return std::unexpected(BluetoothError{.code = BluetoothErrorCode::AdapterUnavailable,
                                                  .detail = "the adapter has no address"});
        }
        return adapter->BluetoothAddress();
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(ToError(error));
    }
}

std::expected<ScanResult, BluetoothError> ScanForControllers(ScanOptions options,
                                                             const std::stop_token& stopToken)
{
    using namespace std::chrono_literals;
    try
    {
        if (const auto ready = CheckAdapter(); !ready)
        {
            return std::unexpected(ready.error());
        }

        // Shared, because a callback may still be running after it is unregistered.
        const auto state = std::make_shared<ScanState>();
        state->options = std::move(options);
        const wda::BluetoothLEAdvertisementWatcher watcher;
        watcher.ScanningMode(wda::BluetoothLEScanningMode::Passive);
        const auto token = watcher.Received([state](const auto& /*sender*/, const auto& arguments) {
            HandleAdvertisement(*state, arguments);
        });
        watcher.Start();
        if (state->options.onStarted)
        {
            state->options.onStarted();
        }

        const auto deadline = std::chrono::steady_clock::now() + state->options.duration;
        while (!stopToken.stop_requested() && !IsFinished(*state) &&
               (!state->options.isNeeded || state->options.isNeeded()) &&
               std::chrono::steady_clock::now() < deadline &&
               watcher.Status() != wda::BluetoothLEAdvertisementWatcherStatus::Aborted)
        {
            std::this_thread::sleep_for(10ms);
        }

        const bool aborted =
            watcher.Status() == wda::BluetoothLEAdvertisementWatcherStatus::Aborted;
        watcher.Received(token);
        if (aborted)
        {
            return std::unexpected(BluetoothError{.code = BluetoothErrorCode::AdapterUnavailable,
                                                  .detail = "Windows stopped the scan"});
        }
        watcher.Stop();

        const std::scoped_lock lock(state->mutex);
        return ScanResult{.controllers =
                              state->found | std::views::values | std::ranges::to<std::vector>(),
                          .truncated = state->truncated};
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(ToError(error));
    }
}

} // namespace switch2::bluetooth
