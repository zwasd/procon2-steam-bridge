#pragma once

#include <expected>
#include <string>

namespace switch2::emulation
{

// Shows the controllers nearby and those used before, on one page. The user connects, disconnects
// and deletes them by number. Returns once the user quits, after disconnecting them all.
[[nodiscard]] std::expected<void, std::string> RunMenu();

} // namespace switch2::emulation
