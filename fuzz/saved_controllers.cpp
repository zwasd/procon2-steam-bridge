#include "switch2/sessions/saved_controllers.h"

#include "require.h"
#include "targets.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <span>
#include <string>

namespace switch2::fuzz
{

void SavedControllers(std::span<const std::byte> data)
{
    std::string text;
    std::ranges::transform(data, std::back_inserter(text),
                           [](std::byte value) { return static_cast<char>(value); });
    const auto controllers = sessions::ParseSavedControllers(text);
    Require(controllers.size() <= sessions::kMaximumControllers, "too many controllers");
    for (const auto& [number, address, sound, volume, name] : controllers)
    {
        Require(number >= 1 && number <= sessions::kMaximumControllers, "impossible number");
        Require(address != 0 && address >> 48U == 0, "impossible address");
        Require(!volume || *volume <= sessions::kMaximumSavedVolume, "impossible volume");
        Require(name.size() <= sessions::kMaximumNameLength && sessions::CleanName(name) == name,
                "impossible name");
        Require(name.empty() ||
                    std::ranges::count(controllers, name, &sessions::SavedController::name) == 1,
                "two controllers have the same name");
        Require(std::ranges::count(controllers, number, &sessions::SavedController::number) == 1,
                "two controllers have the same number");
    }
    Require(sessions::ParseSavedControllers(sessions::FormatSavedControllers(controllers)) ==
                controllers,
            "a saved list changed when it was read again");
}

} // namespace switch2::fuzz
