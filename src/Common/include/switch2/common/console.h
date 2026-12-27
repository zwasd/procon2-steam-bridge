#pragma once

#include <span>
#include <stop_token>
#include <string_view>

namespace switch2::common
{

// Stops the whole program. HandleCtrlC makes Ctrl+C request it.
[[nodiscard]] std::stop_source& StopSource();
[[nodiscard]] bool StopRequested();

// The first press of Ctrl+C requests a clean stop. After that, Windows ends the program.
void HandleCtrlC();

// Calls `run` with all but the first of main's arguments, which is the program's name, and returns
// the exit code. No exception leaves it.
[[nodiscard]] int RunMain(std::span<char* const> programArguments,
                          int (*run)(std::span<const std::string_view> arguments)) noexcept;

} // namespace switch2::common
