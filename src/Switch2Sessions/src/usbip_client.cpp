#include "switch2/sessions/usbip_client.h"

#include <windows.h>

#include <shlobj_core.h>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace switch2::sessions
{

std::expected<std::filesystem::path, std::string> FindUsbipClient()
{
    // Asked of Windows, not of an environment variable, which any program could have changed.
    PWSTR folder = nullptr;
    const HRESULT result =
        SHGetKnownFolderPath(FOLDERID_ProgramFiles, KF_FLAG_DEFAULT, nullptr, &folder);
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> owner(folder, CoTaskMemFree);
    if (FAILED(result))
    {
        return std::unexpected("could not find the Program Files folder");
    }
    auto client = std::filesystem::path(folder) / L"USBip" / L"usbip.exe";
    std::error_code error;
    if (!std::filesystem::is_regular_file(client, error))
    {
        return std::unexpected("usbip-win2 is not installed; see docs/STEAM_TEST_PLAN.md");
    }
    return client;
}

std::wstring MakeAttachCommand(const std::filesystem::path& client, std::uint16_t port,
                               std::string_view busId)
{
    return std::format(LR"("{}" --tcp-port {} attach -r 127.0.0.1 -b {} --once )"
                       L"--receive-mode low-latency",
                       client.wstring(), port, std::wstring(busId.begin(), busId.end()));
}

std::expected<AttachProcess, std::string> AttachProcess::Start(std::uint16_t port,
                                                               std::string_view busId,
                                                               bool showOutput)
{
    const auto client = FindUsbipClient();
    if (!client)
    {
        return std::unexpected(client.error());
    }
    std::wstring command = MakeAttachCommand(*client, port, busId);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (CreateProcessW(client->c_str(), command.data(), nullptr, nullptr, FALSE,
                       showOutput ? 0 : CREATE_NO_WINDOW, nullptr, nullptr, &startup,
                       &process) == FALSE)
    {
        return std::unexpected("starting usbip.exe: " +
                               std::system_category().message(static_cast<int>(GetLastError())));
    }
    CloseHandle(process.hThread);
    return AttachProcess(process.hProcess);
}

AttachProcess::AttachProcess(void* process) : process_(process) {}

AttachProcess::~AttachProcess()
{
    if (process_ != nullptr)
    {
        CloseHandle(process_);
    }
}

AttachProcess::AttachProcess(AttachProcess&& other) noexcept
    : process_(std::exchange(other.process_, nullptr))
{
}

bool AttachProcess::HasFailed()
{
    if (process_ == nullptr || WaitForSingleObject(process_, 0) != WAIT_OBJECT_0)
    {
        return false;
    }
    DWORD code = 1;
    GetExitCodeProcess(process_, &code);
    CloseHandle(std::exchange(process_, nullptr));
    return code != 0;
}

} // namespace switch2::sessions
