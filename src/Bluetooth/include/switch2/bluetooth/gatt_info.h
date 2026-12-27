#pragma once

#include "switch2/bluetooth/types.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace switch2::bluetooth
{

struct GattDescriptorInfo
{
    std::string uuid;
    std::uint16_t handle{};
};

struct GattCharacteristicInfo
{
    std::string uuid;
    std::uint16_t handle{};
    std::vector<std::string> properties;
    std::vector<GattDescriptorInfo> descriptors;
    std::optional<BluetoothError> error; // Set if Windows would not list the descriptors.
};

struct GattServiceInfo
{
    std::string uuid;
    std::uint16_t handle{};
    std::vector<GattCharacteristicInfo> characteristics;
    std::optional<BluetoothError> error; // Set if Windows would not list the contents.
};

} // namespace switch2::bluetooth
