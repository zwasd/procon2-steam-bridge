#pragma once

#include "gatt_support.h"

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/headset_audio.h"

#include <cstddef>
#include <deque>
#include <expected>

namespace switch2::bluetooth
{

// Sends sound to the headphone jack without waiting for each write.
class SoundOutput
{
  public:
    // Every write also has three bytes of its own.
    static constexpr std::size_t kPduSize = protocol::kHeadsetWriteSize + 3;

    explicit SoundOutput(gatt::GattCharacteristic characteristic);

    // Fails if an earlier write failed or too many are still waiting.
    [[nodiscard]] std::expected<void, BluetoothError> Send(const protocol::HeadsetWrite& half);
    // How many writes Windows has not finished. The error says that an earlier one failed.
    [[nodiscard]] std::expected<std::size_t, BluetoothError> Waiting();

  private:
    gatt::GattCharacteristic characteristic_;
    std::deque<winrt::Windows::Foundation::IAsyncOperation<gatt::GattCommunicationStatus>> writes_;
};

} // namespace switch2::bluetooth
