#pragma once

#include <cstdio>
#include <cstdlib>

namespace switch2::fuzz
{

// Unlike assert, this also works in release builds. The fuzzer reports the abort as a crash.
inline void Require(bool condition, const char* rule)
{
    if (!condition)
    {
        static_cast<void>(std::fputs(rule, stderr));
        std::abort();
    }
}

} // namespace switch2::fuzz
