#include "gatt_listing.h"

#include "gatt_support.h"
#include "winrt_support.h"

#include "switch2/bluetooth/gatt_info.h"
#include "switch2/bluetooth/types.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <expected>
#include <span>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

namespace switch2::bluetooth
{
namespace
{

using namespace std::chrono_literals;

constexpr auto kListingTimeout = 60s;

std::string FormatUuid(const winrt::guid& uuid)
{
    // Windows formats these as "{...}".
    const std::string text = winrt::to_string(winrt::to_hstring(uuid));
    return text.substr(1, text.size() - 2);
}

std::vector<std::string> DescribeProperties(gatt::GattCharacteristicProperties properties)
{
    using enum gatt::GattCharacteristicProperties;
    static constexpr std::array names{
        std::pair{Read, "read"},
        std::pair{Write, "write"},
        std::pair{WriteWithoutResponse, "write-without-response"},
        std::pair{Notify, "notify"},
        std::pair{Indicate, "indicate"},
    };
    std::vector<std::string> result;
    for (const auto& [property, name] : names)
    {
        if ((properties & property) == property)
        {
            result.emplace_back(name);
        }
    }
    return result;
}

// Limits the whole listing, however many items the device claims to have.
class ListingLimit
{
  public:
    explicit ListingLimit(std::stop_token stopToken) : stopToken_(std::move(stopToken)) {}

    template <typename Operation>
    auto Wait(const Operation& operation, const std::string& what) const
    {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline_ - std::chrono::steady_clock::now());
        return AwaitGatt(operation,
                         std::clamp<std::chrono::milliseconds>(remaining, 0ms, kGattTimeout), what,
                         stopToken_);
    }

    [[nodiscard]] bool Reached() const
    {
        return stopToken_.stop_requested() || std::chrono::steady_clock::now() >= deadline_;
    }

    // Why nothing more is listed once the limit is reached.
    [[nodiscard]] BluetoothError Error() const
    {
        return {.code = stopToken_.stop_requested() ? BluetoothErrorCode::Stopped
                                                    : BluetoothErrorCode::Timeout,
                .detail = "listing services"};
    }

  private:
    std::stop_token stopToken_;
    std::chrono::steady_clock::time_point deadline_ =
        std::chrono::steady_clock::now() + kListingTimeout;
};

std::expected<std::vector<GattDescriptorInfo>, BluetoothError> DescribeDescriptors(
    const gatt::GattCharacteristic& characteristic, const ListingLimit& limit)
{
    const auto result =
        limit.Wait(characteristic.GetDescriptorsAsync(wdb::BluetoothCacheMode::Uncached),
                   "listing descriptors");
    if (!result)
    {
        return std::unexpected(result.error());
    }
    std::vector<GattDescriptorInfo> descriptors;
    for (const auto& descriptor : result->Descriptors())
    {
        descriptors.push_back(
            {.uuid = FormatUuid(descriptor.Uuid()), .handle = descriptor.AttributeHandle()});
    }
    return descriptors;
}

GattCharacteristicInfo DescribeCharacteristic(const gatt::GattCharacteristic& characteristic,
                                              const ListingLimit& limit)
{
    GattCharacteristicInfo info{.uuid = FormatUuid(characteristic.Uuid()),
                                .handle = characteristic.AttributeHandle(),
                                .properties =
                                    DescribeProperties(characteristic.CharacteristicProperties()),
                                .descriptors = {},
                                .error = {}};
    try
    {
        if (auto descriptors = DescribeDescriptors(characteristic, limit); descriptors)
        {
            info.descriptors = std::move(*descriptors);
        }
        else
        {
            info.error = descriptors.error();
        }
    }
    catch (const winrt::hresult_error& error)
    {
        info.error = ToError(error);
    }
    return info;
}

std::expected<std::vector<GattCharacteristicInfo>, BluetoothError> DescribeCharacteristics(
    const gatt::GattDeviceService& service, const ListingLimit& limit)
{
    const auto result =
        limit.Wait(service.GetCharacteristicsAsync(wdb::BluetoothCacheMode::Uncached),
                   "listing characteristics");
    if (!result)
    {
        return std::unexpected(result.error());
    }
    std::vector<GattCharacteristicInfo> characteristics;
    for (const auto& characteristic : result->Characteristics())
    {
        if (limit.Reached())
        {
            break;
        }
        characteristics.push_back(DescribeCharacteristic(characteristic, limit));
    }
    return characteristics;
}

GattServiceInfo DescribeService(const gatt::GattDeviceService& service, const ListingLimit& limit)
{
    GattServiceInfo info{.uuid = FormatUuid(service.Uuid()),
                         .handle = service.AttributeHandle(),
                         .characteristics = {},
                         .error = {}};
    if (auto characteristics = DescribeCharacteristics(service, limit); characteristics)
    {
        info.characteristics = std::move(*characteristics);
    }
    else
    {
        info.error = characteristics.error();
    }
    if (limit.Reached() && !info.error)
    {
        info.error = limit.Error();
    }
    return info;
}

} // namespace

std::vector<GattServiceInfo> DescribeServices(std::span<const gatt::GattDeviceService> services,
                                              const std::stop_token& stopToken)
{
    const ListingLimit limit(stopToken);
    std::vector<GattServiceInfo> result;
    result.reserve(services.size());
    for (const auto& service : services)
    {
        result.push_back(DescribeService(service, limit));
    }
    return result;
}

} // namespace switch2::bluetooth
