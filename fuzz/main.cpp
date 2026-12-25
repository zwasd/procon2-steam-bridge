// Built once for each target, with SWITCH2_FUZZ_TARGET naming the function to test.
#include "targets.h"

#include <cstddef>
#include <cstdint>
#include <span>

// The fuzzer calls this name.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    switch2::fuzz::SWITCH2_FUZZ_TARGET(std::as_bytes(std::span(data, size)));
    return 0;
}
