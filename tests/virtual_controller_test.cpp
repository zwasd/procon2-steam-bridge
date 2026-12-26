#include "switch2/core/raw_input_queue.h"
#include "switch2/emulation/virtual_controller.h"
#include "switch2/protocol/controller_data.h"
#include "switch2/protocol/input_report.h"
#include "switch2/protocol/rumble.h"

#include "switch2/emulation/descriptors.h"
#include "switch2/emulation/pro_input_report.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

namespace switch2::emulation
{
namespace
{

using protocol::Button;
using testing::Contains;
using testing::HasSubstr;

std::vector<std::byte> Bytes(std::initializer_list<unsigned> values)
{
    std::vector<std::byte> bytes;
    std::ranges::transform(values, std::back_inserter(bytes),
                           [](unsigned value) { return static_cast<std::byte>(value); });
    return bytes;
}

unsigned At(const std::vector<std::byte>& bytes, std::size_t offset)
{
    return std::to_integer<unsigned>(bytes.at(offset));
}

SetupPacket MakeSetup(std::uint8_t requestType, std::uint8_t request, std::uint16_t value,
                      std::uint16_t index, std::uint16_t length)
{
    return {.requestType = requestType,
            .request = request,
            .value = value,
            .index = index,
            .length = length};
}

std::vector<std::byte> Exchange(VirtualController& controller,
                                std::initializer_list<unsigned> command)
{
    EXPECT_TRUE(controller.HandleOut(kCommandEndpoint, Bytes(command)));
    return controller.TakeCommandReply(80).value_or(std::vector<std::byte>{});
}

void StartInput(VirtualController& controller, unsigned report)
{
    Exchange(controller, {0x03, 0x91, 0x00, 0x0A, 0x00, 0x04, 0x00, 0x00, report, 0, 0, 0});
    Exchange(controller, {0x03, 0x91, 0x00, 0x0D, 0x00, 0x08, 0x00, 0x00, 0x01, 0x00, 0xFF, 0xFF,
                          0xFF, 0xFF, 0xFF, 0xFF});
}

TEST(DescriptorsTest, StateTheirOwnLengths)
{
    const auto configuration = ConfigurationDescriptor();
    EXPECT_EQ(At(configuration, 2) | (At(configuration, 3) << 8U), configuration.size());

    // Every descriptor inside starts with its length, and together they must fill it exactly.
    std::size_t offset = 0;
    while (offset < configuration.size())
    {
        ASSERT_GT(At(configuration, offset), 0U);
        offset += At(configuration, offset);
    }
    EXPECT_EQ(offset, configuration.size());

    EXPECT_EQ(At(DeviceDescriptor(), 0), DeviceDescriptor().size());
    EXPECT_EQ(At(HidDescriptor(), 7), HidReportDescriptor().size());
    EXPECT_EQ(At(MicrosoftCompatibleIdDescriptor(), 0), MicrosoftCompatibleIdDescriptor().size());
    EXPECT_EQ(At(MicrosoftPropertiesDescriptor(), 0), MicrosoftPropertiesDescriptor().size());
    for (const std::uint8_t index : std::to_array<std::uint8_t>({0x00, 0x01, 0x02, 0x03, 0xEE}))
    {
        const auto text = StringDescriptor(index);
        ASSERT_TRUE(text.has_value());
        EXPECT_EQ(At(*text, 0), text->size());
    }
}

TEST(DescriptorsTest, DeviceMatchesPublishedIds)
{
    const auto device = DeviceDescriptor();
    EXPECT_EQ(At(device, 8) | (At(device, 9) << 8U), kVendorId);
    EXPECT_EQ(At(device, 10) | (At(device, 11) << 8U), kProductId);
    EXPECT_EQ(At(device, 12) | (At(device, 13) << 8U), kDeviceRevision);
}

TEST(VirtualControllerTest, AnswersEnumeration)
{
    VirtualController controller;
    EXPECT_EQ(controller.HandleControl(MakeSetup(0x80, 0x06, 0x0100, 0, 64), {}),
              DeviceDescriptor());
    EXPECT_EQ(controller.HandleControl(MakeSetup(0x81, 0x06, 0x2200, 0, 0x61), {}),
              HidReportDescriptor());
    EXPECT_EQ(controller.HandleControl(MakeSetup(0xC0, 0x01, 0, 4, 40), {}),
              MicrosoftCompatibleIdDescriptor());
    EXPECT_EQ(controller.HandleControl(MakeSetup(0xC1, 0x01, 1, 5, 500), {}),
              MicrosoftPropertiesDescriptor());
    EXPECT_TRUE(controller.HandleControl(MakeSetup(0x00, 0x09, 1, 0, 0), {}).has_value());
    EXPECT_EQ(controller.HandleControl(MakeSetup(0x80, 0x08, 0, 0, 1), {}), Bytes({1}));
}

// Without this, Windows and Steam could take two controllers for the same one.
TEST(VirtualControllerTest, EachNumberHasItsOwnSerialNumbers)
{
    VirtualController first;
    VirtualController second(2);
    const auto usbSerial = MakeSetup(0x80, 0x06, 0x0303, 0x0409, 64);
    const auto firstSerial = first.HandleControl(usbSerial, {});
    ASSERT_TRUE(firstSerial.has_value());
    EXPECT_EQ(*firstSerial, Bytes({0x06, 0x03, '0', 0, '0', 0})); // As a real one says.
    EXPECT_NE(second.HandleControl(usbSerial, {}), firstSerial);

    const auto readIdentity = {0x02U, 0x91U, 0x00U, 0x01U, 0x00U, 0x08U, 0x00U, 0x00U,
                               0x40U, 0x7EU, 0x00U, 0x00U, 0x00U, 0x30U, 0x01U, 0x00U};
    static_cast<void>(second.HandleControl(MakeSetup(0x23, 0x03, 4, 1, 0), {})); // A port reset.
    const auto firstReply = Exchange(first, readIdentity);
    const auto secondReply = Exchange(second, readIdentity);
    // The reply header, the length, the address and two other bytes come first.
    constexpr std::size_t kLastDigit = 8 + 8 + 2 + 13;
    ASSERT_GT(secondReply.size(), kLastDigit);
    EXPECT_EQ(At(firstReply, kLastDigit), '1');
    EXPECT_EQ(At(secondReply, kLastDigit), '2');
}

TEST(VirtualControllerTest, ShortensDescriptorsToTheRequestedLength)
{
    VirtualController controller;
    const auto start = controller.HandleControl(MakeSetup(0x80, 0x06, 0x0200, 0, 9), {});
    ASSERT_TRUE(start.has_value());
    EXPECT_EQ(start->size(), 9U);
}

TEST(VirtualControllerTest, RefusesAndReportsUnknownRequests)
{
    VirtualController controller;
    EXPECT_FALSE(controller.HandleControl(MakeSetup(0x80, 0x06, 0x0600, 0, 10), {}).has_value());
    EXPECT_FALSE(controller.HandleControl(MakeSetup(0x00, 0x09, 2, 0, 0), {}).has_value());
    EXPECT_FALSE(controller.HandleControl(MakeSetup(0xC1, 0x01, 0, 5, 500), {}).has_value());
    EXPECT_FALSE(controller.HandleOut(3, {}));
    EXPECT_THAT(controller.TakeMessages(), Contains(HasSubstr("refused control request 80 06")));
}

// The commands that SDL sends when it opens the controller, in order.
TEST(VirtualControllerTest, AnswersEveryCommandThatSdlSends)
{
    VirtualController controller;
    for (const unsigned address :
         {0x13000U, 0x13040U, 0x13080U, 0x130C0U, 0x13100U, 0x1FC040U, 0x1FC080U})
    {
        const auto reply =
            Exchange(controller, {0x02, 0x91, 0, 0x01, 0, 0x08, 0, 0, 0, 0, 0, 0, address & 0xFFU,
                                  (address >> 8U) & 0xFFU, (address >> 16U) & 0xFFU, 0});
        ASSERT_EQ(reply.size(), 0x50U);
        EXPECT_EQ(At(reply, 0), 0x02U);
        EXPECT_EQ(At(reply, 1), 0x01U);
        EXPECT_EQ(At(reply, 5), 0xF8U);
        EXPECT_EQ(At(reply, 12) | (At(reply, 13) << 8U) | (At(reply, 14) << 16U), address);
    }
    const std::array<std::initializer_list<unsigned>, 9> commands{{
        {0x07, 0x91, 0, 0x01, 0, 0, 0, 0},
        {0x0C, 0x91, 0, 0x02, 0, 4, 0, 0, 0x27, 0, 0, 0},
        {0x11, 0x91, 0, 0x01, 0, 0, 0, 0},
        {0x0A, 0x91, 0,    0x08, 0, 0x14, 0, 0, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
         0xFF, 0xFF, 0xFF, 0x35, 0, 0x46, 0, 0, 0, 0,    0,    0,    0,    0},
        {0x0C, 0x91, 0, 0x04, 0, 4, 0, 0, 0x27, 0, 0, 0},
        {0x01, 0x91, 0, 0x0C, 0, 0, 0, 0},
        {0x01, 0x91, 0, 0x01, 0, 0, 0, 0},
        {0x08, 0x91, 0, 0x02, 0, 4, 0, 0, 1, 0, 0, 0},
        {0x09, 0x91, 0, 0x07, 0, 8, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0},
    }};
    for (const auto& command : commands)
    {
        EXPECT_GE(Exchange(controller, command).size(), 8U);
    }
    EXPECT_FALSE(controller.NextInputReport().has_value());
    StartInput(controller, 0x09);
    EXPECT_TRUE(controller.NextInputReport().has_value());
    EXPECT_THAT(controller.TakeMessages(), testing::Not(Contains(HasSubstr("unrecognised"))));
}

TEST(VirtualControllerTest, GivesStickCalibrationWhereSdlReadsIt)
{
    VirtualController controller;
    const auto reply =
        Exchange(controller, {0x02, 0x91, 0, 0x01, 0, 0x08, 0, 0, 0, 0, 0, 0, 0x80, 0x30, 0x01, 0});
    ASSERT_EQ(reply.size(), 0x50U);
    const std::size_t start = 0x10 + 0x28;
    EXPECT_EQ(At(reply, start) | ((At(reply, start + 1) & 0xFU) << 8U), 2048U);
    EXPECT_EQ((At(reply, start + 1) >> 4U) | (At(reply, start + 2) << 4U), 2048U);
    EXPECT_EQ(At(reply, start + 3) | ((At(reply, start + 4) & 0xFU) << 8U), 1500U);
    EXPECT_EQ((At(reply, start + 7) >> 4U) | (At(reply, start + 8) << 4U), 1500U);
}

TEST(VirtualControllerTest, SplitsLongRepliesIntoPackets)
{
    VirtualController controller;
    const auto command = Bytes({0x02, 0x91, 0, 1, 0, 8, 0, 0, 0, 0, 0, 0, 0, 0x30, 1, 0});
    ASSERT_TRUE(controller.HandleOut(kCommandEndpoint, command));

    const auto first = controller.TakeCommandReply(64);
    const auto second = controller.TakeCommandReply(64);
    ASSERT_TRUE(first.has_value());
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(first->size(), 64U);
    EXPECT_EQ(second->size(), 16U);
    EXPECT_FALSE(controller.TakeCommandReply(64).has_value());
}

TEST(VirtualControllerTest, DoesNotAnswerUnknownOrMalformedCommands)
{
    VirtualController controller;
    EXPECT_TRUE(Exchange(controller, {}).empty());
    EXPECT_TRUE(Exchange(controller, {0x02, 0x91, 0, 1}).empty());
    EXPECT_TRUE(Exchange(controller, {0x02, 0x91, 0, 1, 0, 8, 0, 0}).empty());       // No data.
    EXPECT_TRUE(Exchange(controller, {0x02, 0x91, 0, 3, 0, 0, 0, 0}).empty());       // Erase.
    EXPECT_TRUE(Exchange(controller, {0x03, 0x91, 0, 0x0A, 0, 1, 0, 0, 7}).empty()); // Bad report.
    EXPECT_THAT(controller.TakeMessages(), Contains(HasSubstr("unrecognised command")));
}

TEST(VirtualControllerTest, ANewCommandReplacesAnUnreadReply)
{
    VirtualController controller;
    for (int i = 0; i < 1000; ++i)
    {
        ASSERT_TRUE(controller.HandleOut(kCommandEndpoint, Bytes({7, 0x91, 0, 1, 0, 0, 0, 0})));
    }
    EXPECT_TRUE(controller.TakeCommandReply(64).has_value());
    EXPECT_FALSE(controller.TakeCommandReply(64).has_value());
}

TEST(VirtualControllerTest, APartlyReadReplyDoesNotShiftTheNextOne)
{
    VirtualController controller;
    ASSERT_TRUE(controller.HandleOut(
        kCommandEndpoint, Bytes({0x02, 0x91, 0, 1, 0, 8, 0, 0, 0, 0, 0, 0, 0x80, 0x30, 1, 0})));
    ASSERT_TRUE(controller.TakeCommandReply(64).has_value()); // Leaves 16 bytes unread.

    const auto next =
        Exchange(controller, {0x02, 0x91, 0, 1, 0, 8, 0, 0, 0, 0, 0, 0, 0xC0, 0x30, 1, 0});

    ASSERT_EQ(next.size(), 0x50U);
    EXPECT_EQ(At(next, 12), 0xC0U);
}

TEST(VirtualControllerTest, PortResetStartsAfresh)
{
    VirtualController controller;
    StartInput(controller, 0x05);
    ASSERT_TRUE(controller.HandleControl(MakeSetup(0x00, 0x09, 1, 0, 0), {}).has_value());
    ASSERT_TRUE(controller.NextInputReport().has_value());

    EXPECT_FALSE(controller.HandleControl(MakeSetup(0x23, 0x03, 1, 1, 0), {}).has_value());
    EXPECT_TRUE(controller.HandleControl(MakeSetup(0x23, 0x03, 4, 1, 0), {}).has_value());

    EXPECT_FALSE(controller.NextInputReport().has_value());
    EXPECT_EQ(controller.HandleControl(MakeSetup(0x80, 0x08, 0, 0, 1), {}), Bytes({0}));
}

TEST(VirtualControllerTest, HandsOverRumbleOnce)
{
    const auto wanted = protocol::MakeRumble(2899);
    const auto bluetooth = protocol::MakeRumbleReport(0, wanted);
    std::vector<std::byte> report(bluetooth.begin(), bluetooth.end());
    report.resize(64);
    report.front() = std::byte{0x02};

    VirtualController controller;
    EXPECT_FALSE(controller.TakeRumble().has_value());
    EXPECT_TRUE(controller.HandleOut(kHidEndpoint, report));
    EXPECT_EQ(controller.TakeRumble(), wanted);
    EXPECT_FALSE(controller.TakeRumble().has_value());

    report.at(1) = std::byte{0}; // Not a marker that we know.
    EXPECT_TRUE(controller.HandleOut(kHidEndpoint, report));
    EXPECT_FALSE(controller.TakeRumble().has_value());
    EXPECT_THAT(controller.TakeMessages(), Contains(HasSubstr("unknown rumble")));
}

std::shared_ptr<const protocol::ControllerData> RealData()
{
    auto data = std::make_shared<protocol::ControllerData>();
    protocol::MemoryBlock sticks{};
    std::ranges::copy(Bytes({0xB3, 0x67, 0x83, 0x2E, 0x66, 0x5E, 0x3A, 0x06, 0x5F}),
                      sticks.begin() + 0x28);
    data->memory.at(2) = sticks; // Address 0x13080.
    data->firmware = Bytes({2, 1, 11});
    return data;
}

TEST(VirtualControllerTest, AnswersWithTheRealControllersData)
{
    VirtualController controller;
    controller.UseControllerData(RealData());
    // A port reset must not lose the data.
    ASSERT_TRUE(controller.HandleControl(MakeSetup(0x23, 0x03, 4, 1, 0), {}).has_value());

    const auto memory =
        Exchange(controller, {0x02, 0x91, 0, 1, 0, 8, 0, 0, 0, 0, 0, 0, 0x80, 0x30, 1, 0});
    ASSERT_EQ(memory.size(), 0x50U);
    EXPECT_EQ(At(memory, 0x10 + 0x28), 0xB3U);
    EXPECT_EQ(Exchange(controller, {0x10, 0x91, 0, 1, 0, 0, 0, 0}),
              Bytes({0x10, 1, 0, 1, 0, 0xF8, 0, 0, 2, 1, 11}));

    // At rest, the left stick is at the real centre.
    StartInput(controller, 0x05);
    const auto report = controller.NextInputReport().value_or(std::vector<std::byte>{});
    ASSERT_EQ(report.size(), 64U);
    const auto state = protocol::ParseCommonInputReport(std::span(report).subspan(1));
    ASSERT_TRUE(state.has_value());
    EXPECT_EQ(state->leftStick.x, 0x7B3U);
    EXPECT_EQ(state->leftStick.y, 0x836U);
    EXPECT_EQ(state->rightStick.x, 2048U);
}

TEST(VirtualControllerTest, ForwardsTheSelectedReportUnchanged)
{
    VirtualController controller;
    core::RawInput input{.kind = protocol::InputReportKind::ProController,
                         .body = std::vector(63, std::byte{0x5A})};
    controller.Forward(input);
    EXPECT_FALSE(controller.NextInputReport().has_value()); // The host has not started input.

    StartInput(controller, 0x09);
    controller.Forward(input);
    const auto report = controller.NextInputReport().value_or(std::vector<std::byte>{});
    ASSERT_EQ(report.size(), 64U);
    EXPECT_EQ(At(report, 0), 0x09U);
    EXPECT_TRUE(std::ranges::equal(std::span(report).subspan(1), input.body));

    // Always the size of one packet, whatever arrives.
    for (const std::size_t size : {0U, 200U})
    {
        input.body.resize(size);
        controller.Forward(input);
        EXPECT_EQ(controller.NextInputReport().value_or(std::vector<std::byte>{}).size(), 64U);
    }

    input.kind = protocol::InputReportKind::Common;
    controller.Forward(input);
    EXPECT_FALSE(controller.NextInputReport().has_value());
}

TEST(VirtualControllerTest, AcknowledgesUnknownCommandsUnlessTheyWouldChangeSomething)
{
    VirtualController controller;
    EXPECT_EQ(Exchange(controller, {0x18, 0x91, 0, 1, 0, 0, 0, 0}),
              Bytes({0x18, 1, 0, 1, 0, 0xF8, 0, 0, 0, 0, 0, 0}));
    EXPECT_THAT(controller.TakeMessages(), Contains(HasSubstr("only acknowledged")));

    for (const unsigned group : {0x02U, 0x03U, 0x0DU, 0x15U})
    {
        EXPECT_TRUE(Exchange(controller, {group, 0x91, 0, 0x77, 0, 0, 0, 0}).empty()) << group;
    }
}

TEST(VirtualControllerTest, RemembersThePlayerLights)
{
    VirtualController controller;
    EXPECT_FALSE(controller.PlayerLights().has_value());
    Exchange(controller, {0x09, 0x91, 0, 7, 0, 8, 0, 0, 0xF3, 0, 0, 0, 0, 0, 0, 0});
    EXPECT_EQ(controller.PlayerLights(), 0x03);
}

TEST(VirtualControllerTest, ResetEndsRumble)
{
    VirtualController controller;
    EXPECT_TRUE(controller.HandleControl(MakeSetup(0x23, 0x03, 0x0004, 1, 0), {}).has_value());
    EXPECT_EQ(controller.TakeRumble(), protocol::MakeRumble(0));
}

TEST(VirtualControllerTest, ShortensLongCommandsInMessages)
{
    VirtualController controller;
    ASSERT_TRUE(controller.HandleOut(kCommandEndpoint, std::vector<std::byte>(65536)));
    const auto messages = controller.TakeMessages();
    ASSERT_EQ(messages.size(), 1U);
    EXPECT_LT(messages.front().size(), 300U);
    EXPECT_THAT(messages.front(), HasSubstr("(65536 bytes)"));
}

TEST(ProInputReportTest, CommonReportSurvivesOurOwnParser)
{
    protocol::CommonInputReport state;
    state.timestampMilliseconds = 0x01020304;
    state.buttons = 0x02CF6FCF;
    state.leftStick = {.x = 0x123, .y = 0x456};
    state.rightStick = {.x = 0xABC, .y = 0xDEF};
    state.batteryMillivolts = 3564;
    state.motion = {.timestampMicroseconds = 0x0A0B0C0D,
                    .temperature = 1,
                    .acceleration = {1, -2, 4096},
                    .rotation = {-5, 6, -7}};

    const auto report = MakeCommonReport(state, 0x07);

    ASSERT_EQ(report.size(), 64U);
    EXPECT_EQ(At(report, 0), 0x05U);
    const auto parsed = protocol::ParseCommonInputReport(std::span(report).subspan(1));
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->timestampMilliseconds, state.timestampMilliseconds);
    EXPECT_EQ(parsed->buttons, state.buttons);
    EXPECT_EQ(parsed->leftStick.y, 0x456U);
    EXPECT_EQ(parsed->rightStick.x, 0xABCU);
    EXPECT_EQ(parsed->batteryMillivolts, 3564U);
    EXPECT_EQ(parsed->motion.timestampMicroseconds, 0x0A0B0C0DU);
    EXPECT_EQ(parsed->motion.acceleration, state.motion.acceleration);
    EXPECT_EQ(parsed->motion.rotation, state.motion.rotation);
}

TEST(ProInputReportTest, PlacesSticksAndCounter)
{
    protocol::CommonInputReport state;
    state.leftStick = {.x = 0x123, .y = 0x456};
    state.rightStick = {.x = 0xABC, .y = 0xDEF};

    const auto report = MakeProReport(state, 7, 0x27, {});

    ASSERT_EQ(report.size(), 64U);
    EXPECT_EQ(At(report, 0), 0x09U);
    EXPECT_EQ(At(report, 1), 7U);
    EXPECT_EQ(std::vector(report.begin() + 6, report.begin() + 12),
              Bytes({0x23, 0x61, 0x45, 0xBC, 0xFA, 0xDE}));
    EXPECT_EQ(At(report, 12), 0x38U);
    EXPECT_EQ(At(report, 15), 0U); // No motion.
}

struct ProButtonCase
{
    Button button;
    std::size_t offset;
    unsigned mask;
};

class ProButtonTest : public testing::TestWithParam<ProButtonCase>
{
};

TEST_P(ProButtonTest, HasItsPublishedBit)
{
    protocol::CommonInputReport state;
    state.buttons = std::to_underlying(GetParam().button);

    const auto report = MakeProReport(state, 0, 0, {});

    for (std::size_t offset = 3; offset < 6; ++offset)
    {
        EXPECT_EQ(At(report, offset), offset == GetParam().offset ? GetParam().mask : 0U);
    }
}

// Offsets include the report ID, as in SDL.
INSTANTIATE_TEST_SUITE_P(
    PublishedLayout, ProButtonTest,
    testing::Values(ProButtonCase{Button::B, 3, 0x01}, ProButtonCase{Button::A, 3, 0x02},
                    ProButtonCase{Button::Y, 3, 0x04}, ProButtonCase{Button::X, 3, 0x08},
                    ProButtonCase{Button::R, 3, 0x10}, ProButtonCase{Button::Zr, 3, 0x20},
                    ProButtonCase{Button::Plus, 3, 0x40},
                    ProButtonCase{Button::RightStick, 3, 0x80},
                    ProButtonCase{Button::Down, 4, 0x01}, ProButtonCase{Button::Right, 4, 0x02},
                    ProButtonCase{Button::Left, 4, 0x04}, ProButtonCase{Button::Up, 4, 0x08},
                    ProButtonCase{Button::L, 4, 0x10}, ProButtonCase{Button::Zl, 4, 0x20},
                    ProButtonCase{Button::Minus, 4, 0x40},
                    ProButtonCase{Button::LeftStick, 4, 0x80}, ProButtonCase{Button::Home, 5, 0x01},
                    ProButtonCase{Button::Capture, 5, 0x02}, ProButtonCase{Button::Gr, 5, 0x04},
                    ProButtonCase{Button::Gl, 5, 0x08}, ProButtonCase{Button::C, 5, 0x10}));

} // namespace
} // namespace switch2::emulation
