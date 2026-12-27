#include "pro_report.h"

#include "gatt_support.h"
#include "winrt_support.h"

#include "switch2/bluetooth/types.h"

#include <array>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <expected>
#include <memory>
#include <mutex>
#include <stop_token>
#include <vector>

namespace switch2::bluetooth
{
namespace
{

// Published by github.com/Akkeoss/Pad2Link, from a recording of what the console writes.
constexpr winrt::guid kReportRateUuid{"679d5510-5a24-4dee-9557-95df80486ecb"};
constexpr std::array kFullReportRate{std::byte{0x85}, std::byte{0x00}};

constexpr std::chrono::milliseconds kReportTimeout{500};

// Waits for one notification. Shared with a callback that may still run afterwards.
struct FirstReport
{
    std::mutex mutex;
    std::condition_variable arrived;
    std::vector<std::byte> data;

    bool Wait()
    {
        std::unique_lock lock(mutex);
        return arrived.wait_for(lock, kReportTimeout, [this] { return !data.empty(); });
    }
};

} // namespace

bool RequestFullReportRate(const gatt::GattCharacteristic& characteristic,
                           const std::stop_token& stopToken)
{
    try
    {
        const auto found = AwaitGatt(characteristic.GetDescriptorsForUuidAsync(
                                         kReportRateUuid, wdb::BluetoothCacheMode::Uncached),
                                     kGattTimeout, "finding the report rate", stopToken);
        if (!found || found->Descriptors().Size() == 0)
        {
            return false;
        }
        const auto written =
            AwaitGatt(found->Descriptors().GetAt(0).WriteValueAsync(ToBuffer(kFullReportRate)),
                      kGattTimeout, "setting the report rate", stopToken);
        return written.has_value();
    }
    catch (const winrt::hresult_error&)
    {
        return false;
    }
}

std::expected<std::vector<std::byte>, BluetoothError> ReceiveOneReport(
    const gatt::GattCharacteristic& characteristic, const std::stop_token& stopToken)
{
    const auto first = std::make_shared<FirstReport>();
    // Also stops listening if Windows throws an error below.
    auto handler = characteristic.ValueChanged(
        winrt::auto_revoke,
        [first](const auto& /*sender*/, const gatt::GattValueChangedEventArgs& arguments) {
            const auto buffer = arguments.CharacteristicValue();
            const auto bytes = ToBytes(buffer);
            const std::scoped_lock lock(first->mutex);
            if (first->data.empty())
            {
                first->data.assign(bytes.begin(), bytes.end());
                first->arrived.notify_all();
            }
        });
    const auto started =
        TurnOnNotifications(characteristic, "turning on the battery report", stopToken);
    // It may only start once its rate is set, as the console does.
    const bool arrived =
        started &&
        (first->Wait() || (RequestFullReportRate(characteristic, stopToken) && first->Wait()));
    handler.revoke();
    const auto stopped =
        AwaitGatt(characteristic.WriteClientCharacteristicConfigurationDescriptorAsync(
                      gatt::GattClientCharacteristicConfigurationDescriptorValue::None),
                  kGattTimeout, "turning off the battery report", stopToken);
    if (!started)
    {
        return std::unexpected(started.error());
    }
    if (!stopped)
    {
        return std::unexpected(stopped.error());
    }
    if (!arrived)
    {
        return std::unexpected(BluetoothError{.code = BluetoothErrorCode::Timeout,
                                              .detail = "no battery report arrived"});
    }
    const std::scoped_lock lock(first->mutex);
    return first->data;
}

} // namespace switch2::bluetooth
