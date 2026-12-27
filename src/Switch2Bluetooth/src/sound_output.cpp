#include "sound_output.h"

#include "gatt_support.h"

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/headset_audio.h"

#include <cstddef>
#include <expected>
#include <utility>

namespace switch2::bluetooth
{
namespace
{

// 160 ms of sound. If more is waiting, the link is too slow.
constexpr std::size_t kMaximumWaiting = 16;

} // namespace

SoundOutput::SoundOutput(gatt::GattCharacteristic characteristic)
    : characteristic_(std::move(characteristic))
{
}

std::expected<void, BluetoothError> SoundOutput::Send(const protocol::HeadsetWrite& half)
{
    const auto waiting = Waiting();
    if (!waiting)
    {
        return std::unexpected(waiting.error());
    }
    if (*waiting >= kMaximumWaiting)
    {
        return std::unexpected(BluetoothError{.code = BluetoothErrorCode::Timeout,
                                              .detail = "the link is too slow for sound"});
    }
    writes_.push_back(characteristic_.WriteValueAsync(ToBuffer(half),
                                                      gatt::GattWriteOption::WriteWithoutResponse));
    return {};
}

std::expected<std::size_t, BluetoothError> SoundOutput::Waiting()
{
    using winrt::Windows::Foundation::AsyncStatus;
    while (!writes_.empty() && writes_.front().Status() != AsyncStatus::Started)
    {
        const auto finished = writes_.front();
        writes_.pop_front();
        if (const auto checked = CheckStatus(finished.GetResults(), "sending sound"); !checked)
        {
            return std::unexpected(checked.error());
        }
    }
    return writes_.size();
}

} // namespace switch2::bluetooth
