#include "switch2/emulation/usbip_session.h"

#include "switch2/emulation/descriptors.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

namespace switch2::emulation
{
namespace
{

using Bytes = std::vector<std::byte>;

void Put16(Bytes& bytes, std::uint32_t value)
{
    bytes.push_back(static_cast<std::byte>((value >> 8U) & 0xFFU));
    bytes.push_back(static_cast<std::byte>(value & 0xFFU));
}

void Put32(Bytes& bytes, std::uint32_t value)
{
    Put16(bytes, value >> 16U);
    Put16(bytes, value & 0xFFFFU);
}

std::uint32_t Get32(const Bytes& bytes, std::size_t offset)
{
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i)
    {
        value = (value << 8U) | std::to_integer<std::uint32_t>(bytes.at(offset + i));
    }
    return value;
}

Bytes ImportRequest(std::string_view busId)
{
    Bytes bytes;
    Put16(bytes, 0x0111);
    Put16(bytes, 0x8003);
    Put32(bytes, 0);
    for (std::size_t i = 0; i < 32; ++i)
    {
        bytes.push_back(i < busId.size() ? static_cast<std::byte>(busId[i]) : std::byte{});
    }
    return bytes;
}

struct Urb
{
    std::uint32_t sequence{};
    std::uint32_t endpoint{};
    bool isRead{};
    std::uint32_t length{};
    std::array<std::uint8_t, 8> setup{};
    std::vector<std::uint8_t> data;
    std::uint32_t packets{};
};

Bytes Submit(const Urb& urb)
{
    Bytes bytes;
    Put32(bytes, 1);
    Put32(bytes, urb.sequence);
    Put32(bytes, 0x00010001);
    Put32(bytes, urb.isRead ? 1 : 0);
    Put32(bytes, urb.endpoint);
    Put32(bytes, 0);
    Put32(bytes, urb.length);
    Put32(bytes, 0);
    Put32(bytes, urb.packets);
    Put32(bytes, 0);
    for (const auto value : urb.setup)
    {
        bytes.push_back(std::byte{value});
    }
    for (const auto value : urb.data)
    {
        bytes.push_back(std::byte{value});
    }
    return bytes;
}

Bytes Unlink(std::uint32_t sequence, std::uint32_t target)
{
    Bytes bytes;
    Put32(bytes, 2);
    Put32(bytes, sequence);
    bytes.resize(20);
    Put32(bytes, target);
    bytes.resize(48);
    return bytes;
}

Urb CommandUrb(std::uint32_t sequence, std::vector<std::uint8_t> command)
{
    const auto length = static_cast<std::uint32_t>(command.size());
    return {.sequence = sequence, .endpoint = 2, .length = length, .data = std::move(command)};
}

class AttachedSessionTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        const Bytes reply = session_.Receive(ImportRequest(kBusId));
        ASSERT_EQ(reply.size(), 320U);
        ASSERT_EQ(Get32(reply, 4), 0U);
        ASSERT_TRUE(Session().IsAttached());
    }

    UsbipSession& Session()
    {
        return session_;
    }

  private:
    UsbipSession session_;
};

TEST(UsbipSessionTest, ListsOneController)
{
    UsbipSession session;
    Bytes request;
    Put16(request, 0x0111);
    Put16(request, 0x8005);
    Put32(request, 0);

    const Bytes reply = session.Receive(request);

    ASSERT_EQ(reply.size(), 8U + 4U + 312U + 8U);
    EXPECT_EQ(Get32(reply, 0), 0x01110005U);
    EXPECT_EQ(Get32(reply, 8), 1U);
    EXPECT_EQ(Get32(reply, 12 + 256 + 32 + 12), 0x057E2069U);
    EXPECT_TRUE(session.IsFinished());
}

TEST(UsbipSessionTest, RefusesUnknownDeviceAndVersion)
{
    UsbipSession unknownDevice;
    const Bytes reply = unknownDevice.Receive(ImportRequest("9-9"));
    ASSERT_EQ(reply.size(), 8U);
    EXPECT_NE(Get32(reply, 4), 0U);
    EXPECT_TRUE(unknownDevice.IsFinished());

    UsbipSession wrongVersion;
    Bytes request = ImportRequest(kBusId);
    request[1] = std::byte{0x06};
    EXPECT_TRUE(wrongVersion.Receive(request).empty());
    EXPECT_TRUE(wrongVersion.IsFinished());
}

TEST(UsbipSessionTest, AcceptsInputOneByteAtATime)
{
    UsbipSession session;
    Bytes input = ImportRequest(kBusId);
    const Bytes urb = Submit({.sequence = 5,
                              .isRead = true,
                              .length = 18,
                              .setup = {0x80, 0x06, 0x00, 0x01, 0, 0, 18, 0}});
    input.insert(input.end(), urb.begin(), urb.end());

    Bytes output;
    for (const std::byte value : input)
    {
        const Bytes part = session.Receive(std::array{value});
        output.insert(output.end(), part.begin(), part.end());
    }

    ASSERT_EQ(output.size(), 320U + 48U + 18U);
    EXPECT_EQ(Get32(output, 320), 3U);
    EXPECT_EQ(Get32(output, 324), 5U);
    EXPECT_EQ(Get32(output, 320 + 24), 18U);
    EXPECT_EQ(Bytes(output.end() - 18, output.end()), DeviceDescriptor());
}

TEST_F(AttachedSessionTest, StallsUnsupportedRequests)
{
    const Bytes control = Session().Receive(Submit(
        {.sequence = 1, .isRead = true, .length = 10, .setup = {0x80, 6, 0, 6, 0, 0, 10, 0}}));
    ASSERT_EQ(control.size(), 48U);
    EXPECT_EQ(static_cast<std::int32_t>(Get32(control, 20)), -32);

    const Bytes endpoint =
        Session().Receive(Submit({.sequence = 2, .endpoint = 5, .isRead = true, .length = 64}));
    ASSERT_EQ(endpoint.size(), 48U);
    EXPECT_EQ(static_cast<std::int32_t>(Get32(endpoint, 20)), -32);
}

TEST_F(AttachedSessionTest, AnswersACommandReadBeforeOrAfterIt)
{
    const std::vector<std::uint8_t> command{7, 0x91, 0, 1, 0, 0, 0, 0};

    EXPECT_TRUE(Session()
                    .Receive(Submit({.sequence = 1, .endpoint = 2, .isRead = true, .length = 64}))
                    .empty());
    EXPECT_EQ(Session().Receive(Submit(CommandUrb(2, command))).size(), 48U + 48U + 9U);

    EXPECT_EQ(Session().Receive(Submit(CommandUrb(3, command))).size(), 48U);
    EXPECT_EQ(Session()
                  .Receive(Submit({.sequence = 4, .endpoint = 2, .isRead = true, .length = 64}))
                  .size(),
              48U + 9U);
}

TEST_F(AttachedSessionTest, SendsOneReportPerTickAfterStart)
{
    static_cast<void>(
        Session().Receive(Submit({.sequence = 1, .endpoint = 1, .isRead = true, .length = 64})));
    static_cast<void>(
        Session().Receive(Submit({.sequence = 2, .endpoint = 1, .isRead = true, .length = 64})));
    EXPECT_TRUE(Session().Tick().empty());

    static_cast<void>(Session().Receive(Submit(
        CommandUrb(3, {3, 0x91, 0, 0x0D, 0, 8, 0, 0, 1, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}))));

    const Bytes first = Session().Tick();
    ASSERT_EQ(first.size(), 48U + 64U);
    EXPECT_EQ(Get32(first, 4), 1U);
    EXPECT_EQ(first.at(48), std::byte{0x09});
    EXPECT_EQ(Get32(Session().Tick(), 4), 2U);
    EXPECT_TRUE(Session().Tick().empty());
}

TEST_F(AttachedSessionTest, CancelsOnlyWaitingReads)
{
    static_cast<void>(
        Session().Receive(Submit({.sequence = 1, .endpoint = 1, .isRead = true, .length = 64})));

    const Bytes cancelled = Session().Receive(Unlink(2, 1));
    ASSERT_EQ(cancelled.size(), 48U);
    EXPECT_EQ(Get32(cancelled, 0), 4U);
    EXPECT_EQ(Get32(cancelled, 4), 2U);
    EXPECT_EQ(static_cast<std::int32_t>(Get32(cancelled, 20)), -104);

    EXPECT_EQ(Get32(Session().Receive(Unlink(3, 1)), 20), 0U);
}

TEST_F(AttachedSessionTest, EndsOnInvalidInput)
{
    const auto endsAfter = [](const Bytes& bytes) {
        UsbipSession fresh;
        static_cast<void>(fresh.Receive(ImportRequest(kBusId)));
        static_cast<void>(fresh.Receive(bytes));
        return fresh.IsFinished();
    };

    EXPECT_TRUE(endsAfter(Submit({.endpoint = 2, .length = 0xFFFFFFFF})));
    EXPECT_TRUE(endsAfter(Submit({.endpoint = 3, .isRead = true, .length = 192, .packets = 8})));
    EXPECT_TRUE(endsAfter(Bytes(48)));
    EXPECT_FALSE(endsAfter(Submit({.endpoint = 1, .isRead = true, .packets = 0xFFFFFFFF})));
}

TEST_F(AttachedSessionTest, LimitsWaitingReads)
{
    const Bytes read = Submit({.sequence = 1, .endpoint = 1, .isRead = true, .length = 64});
    for (int i = 0; i < 257; ++i)
    {
        static_cast<void>(Session().Receive(read));
    }
    EXPECT_TRUE(Session().IsFinished());
}

} // namespace
} // namespace switch2::emulation
