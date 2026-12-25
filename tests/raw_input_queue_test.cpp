#include "switch2/core/raw_input_queue.h"
#include "switch2/protocol/input_report.h"

#include <chrono>
#include <cstddef>

#include <gtest/gtest.h>

namespace switch2::core
{
namespace
{

using namespace std::chrono_literals;

constexpr RawInputQueue::Clock::time_point kStart{10s};

RawInput Report(unsigned value)
{
    return {.kind = protocol::InputReportKind::ProController,
            .body = {static_cast<std::byte>(value)}};
}

TEST(RawInputQueueTest, GivesEachReportOnceInOrder)
{
    RawInputQueue queue;
    queue.Push(Report(1), kStart);
    queue.Push(Report(2), kStart);
    EXPECT_EQ(queue.Take().value_or(RawInput{}).body, Report(1).body);
    EXPECT_EQ(queue.Take().value_or(RawInput{}).body, Report(2).body);
    EXPECT_FALSE(queue.Take().has_value());
}

TEST(RawInputQueueTest, DropsTheOldestWhenFull)
{
    RawInputQueue queue;
    for (unsigned i = 0; i <= RawInputQueue::kMaximumReports; ++i)
    {
        queue.Push(Report(i), kStart);
    }
    EXPECT_EQ(queue.Take().value_or(RawInput{}).body, Report(1).body);
}

TEST(RawInputQueueTest, NoticesSilence)
{
    RawInputQueue queue;
    EXPECT_TRUE(queue.IsSilent(kStart));

    queue.Push(Report(1), kStart);
    EXPECT_FALSE(queue.IsSilent(kStart + RawInputQueue::kMaximumAge));
    EXPECT_TRUE(queue.IsSilent(kStart + RawInputQueue::kMaximumAge + 1ms));

    queue.Clear();
    EXPECT_TRUE(queue.IsSilent(kStart));
    EXPECT_FALSE(queue.Take().has_value());
}

} // namespace
} // namespace switch2::core
