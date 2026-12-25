#include "require.h"
#include "targets.h"

#include "switch2/emulation/usbip_session.h"
#include "switch2/protocol/rumble.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace switch2::fuzz
{
namespace
{

using Bytes = std::vector<std::byte>;

// Asks for the device with bus ID 1-1.
Bytes AttachRequest()
{
    constexpr std::array kStart{std::byte{0x01}, std::byte{0x11}, std::byte{0x80}, std::byte{0x03},
                                std::byte{},     std::byte{},     std::byte{},     std::byte{},
                                std::byte{'1'},  std::byte{'-'},  std::byte{'1'}};
    Bytes request(kStart.begin(), kStart.end());
    request.resize(40);
    return request;
}

// Everything the session sends when it gets `data` in pieces of this size.
Bytes Exchange(emulation::UsbipSession& session, std::span<const std::byte> data,
               std::size_t pieceSize)
{
    Bytes output;
    const auto add = [&output](const Bytes& bytes) {
        output.insert(output.end(), bytes.begin(), bytes.end());
    };
    while (!data.empty())
    {
        const auto piece = data.first(std::min(data.size(), pieceSize));
        add(session.Receive(piece));
        data = data.subspan(piece.size());
    }
    for (int i = 0; i < 4; ++i)
    {
        add(session.Tick());
    }
    return output;
}

} // namespace

void UsbipClient(std::span<const std::byte> data)
{
    if (data.empty())
    {
        return;
    }
    const auto choice = std::to_integer<unsigned>(data.front());
    Bytes input;
    if ((choice & 1U) != 0)
    {
        input = AttachRequest();
    }
    input.insert(input.end(), data.begin() + 1, data.end());

    emulation::UsbipSession whole;
    emulation::UsbipSession split;
    const Bytes expected = Exchange(whole, input, input.size());
    Require(Exchange(split, input, 1 + (choice >> 1U)) == expected,
            "the answer depends on how the network splits the data");
    Require(whole.IsFinished() == split.IsFinished(), "only one of the sessions ended");

    if (const auto rumble = whole.Controller().TakeRumble(); rumble)
    {
        static_cast<void>(protocol::IsSilent(*rumble));
    }
}

} // namespace switch2::fuzz
