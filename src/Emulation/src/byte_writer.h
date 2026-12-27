#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <string_view>
#include <vector>

namespace switch2::emulation
{

using Bytes = std::vector<std::byte>;

template <typename Range> Bytes ToByteVector(const Range& values)
{
    Bytes bytes;
    std::ranges::transform(values, std::back_inserter(bytes),
                           [](auto value) { return static_cast<std::byte>(value); });
    return bytes;
}

inline void Append(Bytes& bytes, std::span<const std::byte> data)
{
    bytes.insert(bytes.end(), data.begin(), data.end());
}

inline void AppendByte(Bytes& bytes, unsigned value)
{
    bytes.push_back(static_cast<std::byte>(value & 0xFFU));
}

inline void AppendLittle16(Bytes& bytes, std::uint32_t value)
{
    AppendByte(bytes, value);
    AppendByte(bytes, value >> 8U);
}

inline void AppendLittle32(Bytes& bytes, std::uint32_t value)
{
    AppendLittle16(bytes, value);
    AppendLittle16(bytes, value >> 16U);
}

inline void AppendBig16(Bytes& bytes, std::uint32_t value)
{
    AppendByte(bytes, value >> 8U);
    AppendByte(bytes, value);
}

inline void AppendBig32(Bytes& bytes, std::uint32_t value)
{
    AppendBig16(bytes, value >> 16U);
    AppendBig16(bytes, value);
}

inline void AppendZeros(Bytes& bytes, std::size_t count)
{
    bytes.insert(bytes.end(), count, std::byte{});
}

// Writes ASCII text and fills the rest of the field with zeros. Longer text is cut.
inline void AppendPadded(Bytes& bytes, std::string_view text, std::size_t size)
{
    text = text.substr(0, size);
    Append(bytes, std::as_bytes(std::span(text)));
    AppendZeros(bytes, size - text.size());
}

inline void AppendUtf16(Bytes& bytes, std::string_view ascii)
{
    for (const char character : ascii)
    {
        AppendLittle16(bytes, static_cast<unsigned char>(character));
    }
}

} // namespace switch2::emulation
