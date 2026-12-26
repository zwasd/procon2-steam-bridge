#include "targets.h"

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <span>
#include <string>
#include <string_view>

#include <gtest/gtest.h>

namespace switch2::fuzz
{
namespace
{

// Runs a fuzz target on every saved input. A broken rule ends the program, which fails the test.
void Replay(std::string_view target, void (*run)(std::span<const std::byte>))
{
    int count = 0;
    for (const auto& entry :
         std::filesystem::directory_iterator(std::filesystem::path(SWITCH2_FUZZ_CORPUS) / target))
    {
        SCOPED_TRACE(entry.path().filename().string());
        std::ifstream file(entry.path(), std::ios::binary);
        ASSERT_TRUE(file.is_open());
        const std::string content(std::istreambuf_iterator<char>(file), {});
        const auto bytes = std::as_bytes(std::span(content));
        run(bytes);
        run(bytes.first(bytes.size() / 2));
        ++count;
    }
    EXPECT_GT(count, 0);
}

TEST(FuzzCorpusTest, BluetoothReports)
{
    Replay("BluetoothReports", BluetoothReports);
}

TEST(FuzzCorpusTest, BluetoothReplies)
{
    Replay("BluetoothReplies", BluetoothReplies);
}

TEST(FuzzCorpusTest, SavedControllers)
{
    Replay("SavedControllers", SavedControllers);
}

TEST(FuzzCorpusTest, UsbipClient)
{
    Replay("UsbipClient", UsbipClient);
}

} // namespace
} // namespace switch2::fuzz
