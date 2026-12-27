#include "switch2/common/errors.h"

#include "switch2/bluetooth/types.h"

#include <winrt/base.h>

#include <exception>
#include <format>
#include <string>

namespace switch2::common
{

std::string Describe(const bluetooth::BluetoothError& error)
{
    return std::format("{}: {}", bluetooth::ToString(error.code), error.detail);
}

std::string DescribeCurrentException()
{
    try
    {
        throw;
    }
    catch (const winrt::hresult_error& error)
    {
        return winrt::to_string(error.message());
    }
    catch (const std::exception& error)
    {
        return error.what();
    }
    catch (...)
    {
        return "unexpected error";
    }
}

} // namespace switch2::common
