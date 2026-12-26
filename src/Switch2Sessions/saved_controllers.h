#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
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
    bool sound{};                   // Whether to play sound through its headphone jack.
    std::optional<unsigned> volume; // Of that sound. Nothing if the user never set it.
    std::string name;               // Chosen by the user, see CleanName. Empty if there is none.

    bool operator==(const SavedController&) const = default;
};

inline constexpr unsigned kMaximumSavedVolume = 10;
inline constexpr std::size_t kMaximumNameLength = 90; // Bytes of UTF-8. At least 30 characters.

// Without spaces around it, without control characters, which could also change the console, and
// not too long.
[[nodiscard]] std::string CleanName(std::string_view name);
// What a controller without a name is called.
[[nodiscard]] std::string DefaultName(unsigned number);
// Whether the names are too alike to tell apart. Ignores the case of English letters.
[[nodiscard]] bool IsSameName(std::string_view one, std::string_view other);
// Whether it is what another controller is called without a name, now or later.
[[nodiscard]] bool IsDefaultNameOfAnother(std::string_view name, unsigned number);

// One line for each: the number and the full address, then "volume" and a number if the user set
// it, then "sound" if that is on, then "name" and the rest of the line if it has one. Lines that
// are damaged, or that repeat a number or an address, are left out. A repeated name is removed.
[[nodiscard]] std::vector<SavedController> ParseSavedControllers(std::string_view text);
[[nodiscard]] std::string FormatSavedControllers(std::span<const SavedController> controllers);

// These use controllers.txt, see saved_file.h. It holds no keys. The errors are messages for the
// user.
[[nodiscard]] std::expected<std::vector<SavedController>, std::string> LoadControllers();
[[nodiscard]] std::expected<void, std::string> SaveControllers(
    std::span<const SavedController> controllers);

} // namespace switch2::emulation
