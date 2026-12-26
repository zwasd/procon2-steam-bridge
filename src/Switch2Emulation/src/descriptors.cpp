#include "switch2/emulation/descriptors.h"

#include "byte_writer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string_view>
#include <vector>

namespace switch2::emulation
{
namespace
{

// Published by github.com/ndeadly/switch2_controller_research, with these differences:
// - The class and revision match what Windows recorded for a real controller (2026-12-25).
// - The audio interfaces and the names of the configuration and interfaces are left out.
constexpr auto kDevice = std::to_array<std::uint8_t>({
    0x12,
    0x01, // Length, device descriptor
    0x00,
    0x02, // USB 2.0
    0x00,
    0x00,
    0x00, // Class is set by each interface
    0x40, // Control packet size 64
    0x7E,
    0x05, // Vendor
    0x69,
    0x20, // Product
    0x01,
    0x02, // Revision
    0x01,
    0x02,
    0x03, // Manufacturer, product and serial strings
    0x01, // One configuration
});

constexpr auto kHid = std::to_array<std::uint8_t>({
    // HID 1.11, no country, one report descriptor of 0x61 bytes.
    0x09,
    0x21,
    0x11,
    0x01,
    0x00,
    0x01,
    0x22,
    0x61,
    0x00, //
});

constexpr auto kHidReport = std::to_array<std::uint8_t>({
    // Game pad.
    0x05,
    0x01,
    0x09,
    0x05,
    0xA1,
    0x01,
    // Input report 5: 63 bytes.
    0x85,
    0x05,
    0x05,
    0xFF,
    0x09,
    0x01,
    0x15,
    0x00,
    0x26,
    0xFF,
    0x00,
    0x95,
    0x3F,
    0x75,
    0x08,
    0x81,
    0x02,
    // Input report 9: 2 bytes.
    0x85,
    0x09,
    0x09,
    0x01,
    0x95,
    0x02,
    0x81,
    0x02,
    // 21 buttons and 3 bits of padding.
    0x05,
    0x09,
    0x19,
    0x01,
    0x29,
    0x15,
    0x25,
    0x01,
    0x95,
    0x15,
    0x75,
    0x01,
    0x81,
    0x02,
    0x95,
    0x01,
    0x75,
    0x03,
    0x81,
    0x03,
    // Four 12-bit stick values.
    0x05,
    0x01,
    0x09,
    0x01,
    0xA1,
    0x00,
    0x09,
    0x30,
    0x09,
    0x31,
    0x09,
    0x33,
    0x09,
    0x35,
    0x26,
    0xFF,
    0x0F,
    0x95,
    0x04,
    0x75,
    0x0C,
    0x81,
    0x02,
    0xC0,
    // 52 more bytes.
    0x05,
    0xFF,
    0x09,
    0x02,
    0x26,
    0xFF,
    0x00,
    0x95,
    0x34,
    0x75,
    0x08,
    0x81,
    0x02,
    // Output report 2: 63 bytes.
    0x85,
    0x02,
    0x09,
    0x01,
    0x95,
    0x3F,
    0x91,
    0x02,
    0xC0, //
});
static_assert(kHidReport.size() == 0x61, "The HID descriptor states this length");

// As Windows recorded it for a real controller (2026-12-25).
constexpr std::string_view kCommandInterfaceGuid = "{6F13725E-EF0E-4FD3-AE5F-B2DE989EC825}";

Bytes MakeString(std::string_view text)
{
    Bytes bytes;
    AppendByte(bytes, static_cast<unsigned>(2 + (2 * text.size())));
    AppendByte(bytes, 0x03);
    AppendUtf16(bytes, text);
    return bytes;
}

} // namespace

std::vector<std::byte> DeviceDescriptor()
{
    return ToByteVector(kDevice);
}

std::vector<std::byte> ConfigurationDescriptor()
{
    static constexpr auto kHeader = std::to_array<std::uint8_t>({
        0x09,
        0x02,
        0x40,
        0x00, // Length, configuration descriptor, total length 64
        kInterfaceCount,
        0x01,
        0x00,
        0xC0,
        0xFA, // Self-powered, up to 500 mA
        0x09,
        0x04,
        kHidInterface,
        0x00,
        0x02,
        0x03,
        0x00,
        0x00,
        0x00, // HID interface
    });
    static constexpr auto kRest = std::to_array<std::uint8_t>({
        0x07, 0x05, 0x81,
        0x03, 0x40, 0x00,
        0x04, // Interrupt in, 4 ms
        0x07, 0x05, 0x01,
        0x03, 0x40, 0x00,
        0x04, // Interrupt out, 4 ms
        0x09, 0x04, kCommandInterface,
        0x00, 0x02, 0xFF,
        0x00, 0x00, 0x00, // Command interface
        0x07, 0x05, 0x02,
        0x02, 0x40, 0x00,
        0x00, // Bulk out
        0x07, 0x05, 0x82,
        0x02, 0x40, 0x00,
        0x00, // Bulk in
    });
    static_assert(kHeader.size() + kHid.size() + kRest.size() == 0x40);

    Bytes bytes = ToByteVector(kHeader);
    Append(bytes, HidDescriptor());
    Append(bytes, ToByteVector(kRest));
    return bytes;
}

std::vector<std::byte> HidDescriptor()
{
    return ToByteVector(kHid);
}

std::vector<std::byte> HidReportDescriptor()
{
    return ToByteVector(kHidReport);
}

std::optional<std::vector<std::byte>> StringDescriptor(std::uint8_t index, unsigned number)
{
    switch (index)
    {
    case 0x00: // The only language: US English.
        return ToByteVector(std::array{0x04, 0x03, 0x09, 0x04});
    case 0x01:
        return MakeString("Nintendo");
    case 0x02:
        return MakeString("Switch 2 Pro Controller");
    case 0x03:
        // Real ones all say 00. Windows and games could confuse two of them.
        return MakeString(std::format("{:02}", number - 1));
    case 0xEE: // Tells Windows how to ask for the Microsoft descriptors.
    {
        Bytes bytes = MakeString("MSFT100");
        bytes[0] = std::byte{0x12};
        AppendLittle16(bytes, kMicrosoftVendorCode);
        return bytes;
    }
    default:
        return std::nullopt;
    }
}

// Layouts from Microsoft's "OS 1.0 Descriptors Specification".
std::vector<std::byte> MicrosoftCompatibleIdDescriptor()
{
    Bytes bytes;
    AppendLittle32(bytes, 40);
    AppendLittle16(bytes, 0x0100);
    AppendLittle16(bytes, 0x0004);
    AppendByte(bytes, 1); // One section.
    AppendZeros(bytes, 7);
    AppendByte(bytes, kCommandInterface);
    AppendByte(bytes, 1);
    AppendPadded(bytes, "WINUSB", 8);
    AppendZeros(bytes, 8 + 6);
    return bytes;
}

std::vector<std::byte> MicrosoftPropertiesDescriptor()
{
    constexpr std::string_view kName = "DeviceInterfaceGUID";
    constexpr std::size_t kNameSize = (kName.size() + 1) * 2;
    constexpr std::size_t kValueSize = (kCommandInterfaceGuid.size() + 1) * 2;
    constexpr std::size_t kSectionSize = 14 + kNameSize + kValueSize;

    Bytes bytes;
    AppendLittle32(bytes, static_cast<std::uint32_t>(10 + kSectionSize));
    AppendLittle16(bytes, 0x0100);
    AppendLittle16(bytes, 0x0005);
    AppendLittle16(bytes, 1); // One property.
    AppendLittle32(bytes, static_cast<std::uint32_t>(kSectionSize));
    AppendLittle32(bytes, 1); // A text value.
    AppendLittle16(bytes, static_cast<std::uint32_t>(kNameSize));
    AppendUtf16(bytes, kName);
    AppendLittle16(bytes, 0);
    AppendLittle32(bytes, static_cast<std::uint32_t>(kValueSize));
    AppendUtf16(bytes, kCommandInterfaceGuid);
    AppendLittle16(bytes, 0);
    return bytes;
}

} // namespace switch2::emulation
