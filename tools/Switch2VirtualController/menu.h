#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <string>

namespace switch2::emulation
{

// Shows the controllers nearby until the user picks one, and returns its address. Nothing if the
// user quits. It only listens: it does not connect to anything.
[[nodiscard]] std::expected<std::optional<std::uint64_t>, std::string> ChooseFromMenu();

} // namespace switch2::emulation
