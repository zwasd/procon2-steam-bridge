#include "switch2/sessions/usbip_client.h"

#include "known_folder.h"

#include <windows.h>

#include <knownfolders.h>

#include <winrt/base.h>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <system_error>

namespace switch2::sessions
{

std::expected<std::filesystem::path, std::string> FindUsbipClient()
{
    const auto folder = FindKnownFolder(FOLDERID_ProgramFiles);
    if (!folder)
    {
        return std::unexpected("could not find the Program Files folder");
    }
    auto client = *folder / L"USBip" / L"usbip.exe";
    std::error_code error;
    if (!std::filesystem::is_regular_file(client, error))
    {
        return std::unexpected("usbip-win2 is not installed; see docs/STEAM_TEST_PLAN.md");
    }
    return client;
}

// Adapted from Pad2Link. See THIRD_PARTY_NOTICES.txt.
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
    const winrt::handle thread(process.hThread); // Not needed.
    return AttachProcess(winrt::handle(process.hProcess));
}

bool AttachProcess::HasFailed()
{
    if (!process_ || WaitForSingleObject(process_.get(), 0) != WAIT_OBJECT_0)
    {
        return false;
    }
    DWORD code = 1;
    GetExitCodeProcess(process_.get(), &code);
    process_.close();
    return code != 0;
}

} // namespace switch2::sessions
