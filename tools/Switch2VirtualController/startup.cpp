#include "startup.h"

#include <windows.h>

#include <expected>
#include <filesystem>
#include <format>
#include <string>
#include <system_error>

namespace switch2::emulation
{
namespace
{

constexpr const wchar_t* kKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* kValue = L"Switch2Windows";
constexpr DWORD kLongestPath = 32768; // Of any path in Windows.

// Empty if Windows does not say.
std::filesystem::path ThisProgram()
{
    std::wstring path(kLongestPath, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), kLongestPath);
    path.resize(length < kLongestPath ? length : 0);
    return path;
}

} // namespace

std::wstring MakeStartupCommand(const std::filesystem::path& program)
{
    return std::format(L"\"{}\" {}", program.wstring(), kSignInOption);
}

bool StartsWithWindows()
{
    const auto wanted = MakeStartupCommand(ThisProgram());
    // One more for the end of the text. Anything longer is another command.
    std::wstring found(wanted.size() + 1, L'\0');
    auto bytes = static_cast<DWORD>(found.size() * sizeof(wchar_t));
    if (RegGetValueW(HKEY_CURRENT_USER, kKey, kValue, RRF_RT_REG_SZ, nullptr, found.data(),
                     &bytes) != ERROR_SUCCESS)
    {
        return false;
    }
    found.resize((bytes / sizeof(wchar_t)) - 1);
    return found == wanted;
}

std::expected<void, std::string> SetStartsWithWindows(bool on)
{
    LSTATUS result = ERROR_SUCCESS;
    if (on)
    {
        const auto program = ThisProgram();
        if (program.empty())
        {
            return std::unexpected("Start with Windows was not changed: unknown program folder");
        }
        const auto command = MakeStartupCommand(program);
        result = RegSetKeyValueW(HKEY_CURRENT_USER, kKey, kValue, REG_SZ, command.c_str(),
                                 static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    }
    else
    {
        result = RegDeleteKeyValueW(HKEY_CURRENT_USER, kKey, kValue);
        if (result == ERROR_FILE_NOT_FOUND)
        {
            result = ERROR_SUCCESS;
        }
    }
    if (result != ERROR_SUCCESS)
    {
        return std::unexpected("Start with Windows was not changed: " +
                               std::system_category().message(static_cast<int>(result)));
    }
    return {};
}

} // namespace switch2::emulation
