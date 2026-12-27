#include "switch2/bluetooth/pairing_crypto.h"

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/pairing.h"

#include <windows.h>

#include <bcrypt.h>

#include <cstdint>
#include <expected>
#include <format>
#include <string_view>

namespace switch2::bluetooth
{
namespace
{

std::unexpected<BluetoothError> Failure(std::string_view what, NTSTATUS status)
{
    return std::unexpected(BluetoothError{
        .code = BluetoothErrorCode::SystemError,
        .detail = std::format("{} (0x{:08X})", what, static_cast<std::uint32_t>(status))});
}

PUCHAR AsBytes(void* data)
{
    return static_cast<PUCHAR>(data);
}

} // namespace

std::expected<protocol::PairingKey, BluetoothError> MakeRandomKey()
{
    protocol::PairingKey key{};
    const NTSTATUS status =
        BCryptGenRandom(nullptr, AsBytes(key.data()), static_cast<ULONG>(key.size()),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (!BCRYPT_SUCCESS(status))
    {
        return Failure("making a random key", status);
    }
    return key;
}

std::expected<protocol::PairingKey, BluetoothError> Encrypt(const protocol::ChallengeInput& input)
{
    protocol::ChallengeInput copy = input; // Windows does not promise to leave these unchanged.
    BCRYPT_KEY_HANDLE key = nullptr;
    NTSTATUS status = BCryptGenerateSymmetricKey(BCRYPT_AES_ECB_ALG_HANDLE, &key, nullptr, 0,
                                                 AsBytes(copy.key.data()),
                                                 static_cast<ULONG>(copy.key.size()), 0);
    if (!BCRYPT_SUCCESS(status))
    {
        return Failure("preparing a key", status);
    }
    protocol::PairingKey result{};
    ULONG written = 0;
    status = BCryptEncrypt(key, AsBytes(copy.data.data()), static_cast<ULONG>(copy.data.size()),
                           nullptr, nullptr, 0, AsBytes(result.data()),
                           static_cast<ULONG>(result.size()), &written, 0);
    BCryptDestroyKey(key);
    if (!BCRYPT_SUCCESS(status) || written != result.size())
    {
        return Failure("encrypting", status);
    }
    return result;
}

} // namespace switch2::bluetooth
