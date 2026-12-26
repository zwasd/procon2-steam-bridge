#pragma once

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace switch2::emulation
{

inline constexpr unsigned kMaximumControllers = 9; // One key for each.

// A controller that was connected before. It keeps its number, from 1 to kMaximumControllers, so
// that Steam also sees the same one again.
struct SavedController
{
    unsigned number{};
    std::uint64_t address{};

    bool operator==(const SavedController&) const = default;
};

// One line for each: the number and the full address. Lines that are damaged, or that repeat a
// number or an address, are left out.
[[nodiscard]] std::vector<SavedController> ParseSavedControllers(std::string_view text);
[[nodiscard]] std::string FormatSavedControllers(std::span<const SavedController> controllers);

// These use controllers.txt in the Switch2Windows folder of the user's local application data. It
// holds no keys. The errors are messages for the user.
[[nodiscard]] std::expected<std::vector<SavedController>, std::string> LoadControllers();
[[nodiscard]] std::expected<void, std::string> SaveControllers(
    std::span<const SavedController> controllers);

} // namespace switch2::emulation
