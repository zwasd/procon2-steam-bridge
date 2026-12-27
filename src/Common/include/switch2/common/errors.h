#pragma once

#include "switch2/bluetooth/types.h"

#include <string>

namespace switch2::common
{

[[nodiscard]] std::string Describe(const bluetooth::BluetoothError& error);

// What went wrong, for the user. Call this only inside a catch block. It also knows the exceptions
// of WinRT, which are not of type std::exception.
[[nodiscard]] std::string DescribeCurrentException();

} // namespace switch2::common
