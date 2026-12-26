#include "command_channel.h"

#include "gatt_support.h"
#include "winrt_support.h"

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/command.h"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <expected>
#include <format>
#include <iterator>
#include <memory>
#include <mutex>
#include <span>
#include <stop_token>
#include <utility>
#include <vector>

namespace switch2::bluetooth
{
namespace
{

using namespace std::chrono_literals;

constexpr auto kReplyTimeout = 3s;
constexpr std::size_t kMaximumReplies = 16;

} // namespace

struct CommandChannel::Replies
{
    std::mutex mutex;
    std::condition_variable arrived;
    std::vector<std::vector<std::byte>> waiting;
};

CommandChannel::CommandChannel(gatt::GattCharacteristic commands, gatt::GattCharacteristic replies,
                               std::stop_token stopToken)
    : commands_(std::move(commands)), replies_(std::move(replies)),
      stopToken_(std::move(stopToken)), received_(std::make_shared<Replies>())
{
    handler_ = replies_.ValueChanged(
        winrt::auto_revoke,
        [received = received_](const auto& /*sender*/,
                               const gatt::GattValueChangedEventArgs& arguments) {
            const auto buffer = arguments.CharacteristicValue();
            const auto bytes = ToBytes(buffer);
            const std::scoped_lock lock(received->mutex);
            if (received->waiting.size() < kMaximumReplies)
            {
                received->waiting.emplace_back(bytes.begin(), bytes.end());
                received->arrived.notify_one();
            }
        });
}

std::expected<CommandChannel, BluetoothError> CommandChannel::Open(
    const gatt::GattCharacteristic& commands, const gatt::GattCharacteristic& replies,
    std::stop_token stopToken)
{
    CommandChannel channel(commands, replies, std::move(stopToken));
    if (const auto enabled =
            TurnOnNotifications(replies, "turning on command replies", channel.stopToken_);
        !enabled)
    {
        return std::unexpected(enabled.error());
    }
    return channel;
}

std::expected<std::vector<std::byte>, BluetoothError> CommandChannel::Send(
    std::span<const std::byte> command) const
{
    {
        const std::scoped_lock lock(received_->mutex);
        received_->waiting.clear();
    }
    const auto sent = AwaitGatt(
        commands_.WriteValueAsync(ToBuffer(command), gatt::GattWriteOption::WriteWithoutResponse),
        kGattTimeout, "sending a command", stopToken_);
    if (!sent)
    {
        return std::unexpected(sent.error());
    }
    return WaitForReply(command);
}

std::expected<std::vector<std::byte>, BluetoothError> CommandChannel::WaitForReply(
    std::span<const std::byte> command) const
{
    const auto deadline = std::chrono::steady_clock::now() + kReplyTimeout;
    std::unique_lock lock(received_->mutex);
    while (true)
    {
        for (auto& reply : std::exchange(received_->waiting, {}))
        {
            const auto accepted = protocol::CheckReply(command, reply);
            if (accepted)
            {
                return std::move(reply);
            }
            if (accepted.error() == protocol::ReplyError::Rejected)
            {
                return std::unexpected(
                    BluetoothError{.code = BluetoothErrorCode::CommandRejected,
                                   .detail = "the controller replied" + FormatBytes(reply)});
            }
        }
        if (stopToken_.stop_requested())
        {
            return std::unexpected(BluetoothError{.code = BluetoothErrorCode::Stopped,
                                                  .detail = "waiting for a command reply"});
        }
        if (std::chrono::steady_clock::now() >= deadline)
        {
            return std::unexpected(BluetoothError{.code = BluetoothErrorCode::Timeout,
                                                  .detail = "waiting for a command reply"});
        }
        // Wakes regularly to notice a stop request.
        received_->arrived.wait_for(lock, 50ms);
    }
}

std::string FormatBytes(std::span<const std::byte> bytes)
{
    std::string text;
    for (const std::byte value : bytes)
    {
        std::format_to(std::back_inserter(text), " {:02x}", std::to_integer<unsigned>(value));
    }
    return text;
}

} // namespace switch2::bluetooth
