#include "switch2/common/errors.h"

#include <windows.h>

#include <winrt/base.h>

#include <stdexcept>
#include <string>

#include <gtest/gtest.h>

namespace switch2::common
{
namespace
{

template <typename Exception> std::string DescribeThrown(const Exception& exception)
{
    try
    {
        throw exception;
    }
    catch (...)
    {
        return DescribeCurrentException();
    }
}

TEST(ErrorsTest, DescribesEveryKindOfException)
{
    EXPECT_EQ(DescribeThrown(std::runtime_error("no memory")), "no memory");
    EXPECT_EQ(DescribeThrown(winrt::hresult_error(E_FAIL, L"no adapter")), "no adapter");
    EXPECT_EQ(DescribeThrown(1), "unexpected error");
}

} // namespace
} // namespace switch2::common
