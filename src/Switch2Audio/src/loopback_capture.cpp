#include "switch2/audio/loopback_capture.h"

#include "switch2/audio/sound_buffer.h"

#include <windows.h>

#include <unknwn.h> // Before C++/WinRT, which then supports ordinary COM interfaces.

#include <winrt/base.h>

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <mmreg.h>

#include <chrono>
#include <cstddef>
#include <functional>
#include <span>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace switch2::audio
{
namespace
{

using namespace std::chrono_literals;

constexpr auto kPollInterval = 5ms;
constexpr auto kDeviceCheckInterval = 500ms;
constexpr auto kRetryDelay = 1s;

WAVEFORMATEX FloatStereo()
{
    constexpr WORD kBitsPerByte = 8;
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = static_cast<WORD>(kChannels);
    format.nSamplesPerSec = kSampleRate;
    format.wBitsPerSample = static_cast<WORD>(sizeof(float) * kBitsPerByte);
    format.nBlockAlign = static_cast<WORD>(sizeof(float) * kChannels);
    format.nAvgBytesPerSec = kSampleRate * format.nBlockAlign;
    return format;
}

winrt::com_ptr<IMMDevice> DefaultDevice(IMMDeviceEnumerator& devices)
{
    winrt::com_ptr<IMMDevice> device;
    winrt::check_hresult(devices.GetDefaultAudioEndpoint(eRender, eConsole, device.put()));
    return device;
}

std::wstring IdOf(IMMDevice& device)
{
    LPWSTR text = nullptr;
    winrt::check_hresult(device.GetId(&text));
    std::wstring id(text);
    CoTaskMemFree(text);
    return id;
}

void CopyPackets(IAudioCaptureClient& capture, SoundBuffer& buffer)
{
    UINT32 frames = 0;
    winrt::check_hresult(capture.GetNextPacketSize(&frames));
    while (frames != 0)
    {
        BYTE* data = nullptr;
        DWORD flags = 0;
        winrt::check_hresult(capture.GetBuffer(&data, &frames, &flags, nullptr, nullptr));
        const std::size_t count = std::size_t{frames} * kChannels;
        if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0)
        {
            buffer.Write(std::vector<float>(count));
        }
        else
        {
            // Windows describes the buffer as bytes, but we asked for floats.
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
            buffer.Write(std::span(reinterpret_cast<const float*>(data), count));
        }
        winrt::check_hresult(capture.ReleaseBuffer(frames));
        winrt::check_hresult(capture.GetNextPacketSize(&frames));
    }
}

// Returns when a stop is requested or another device became the default. Throws if the device
// fails, for example because it was unplugged.
void CaptureDevice(const std::stop_token& stopToken, SoundBuffer& buffer,
                   const std::function<void()>& onStarted)
{
    const auto devices =
        winrt::create_instance<IMMDeviceEnumerator>(__uuidof(MMDeviceEnumerator), CLSCTX_ALL);
    const auto device = DefaultDevice(*devices);
    const auto id = IdOf(*device);
    winrt::com_ptr<IAudioClient> client;
    winrt::check_hresult(
        device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, client.put_void()));
    const auto format = FloatStereo();
    constexpr REFERENCE_TIME kBufferTime = 2'000'000; // 200 ms, in units of 100 ns.
    winrt::check_hresult(client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                            AUDCLNT_STREAMFLAGS_LOOPBACK |
                                                AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                                                AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
                                            kBufferTime, 0, &format, nullptr));
    winrt::com_ptr<IAudioCaptureClient> capture;
    winrt::check_hresult(client->GetService(__uuidof(IAudioCaptureClient), capture.put_void()));
    winrt::check_hresult(client->Start());
    onStarted();
    auto nextCheck = std::chrono::steady_clock::now() + kDeviceCheckInterval;
    while (!stopToken.stop_requested())
    {
        CopyPackets(*capture, buffer);
        if (const auto now = std::chrono::steady_clock::now(); now >= nextCheck)
        {
            if (IdOf(*DefaultDevice(*devices)) != id)
            {
                return;
            }
            nextCheck = now + kDeviceCheckInterval;
        }
        std::this_thread::sleep_for(kPollInterval);
    }
}

} // namespace

void CapturePcSound(const std::stop_token& stopToken, SoundBuffer& buffer,
                    const std::function<void(const std::string&)>& onProblem)
{
    winrt::init_apartment();
    bool reported = false;
    while (!stopToken.stop_requested())
    {
        try
        {
            CaptureDevice(stopToken, buffer, [&reported] { reported = false; });
        }
        catch (const winrt::hresult_error& error)
        {
            if (!std::exchange(reported, true))
            {
                onProblem("the PC's sound is unavailable: " + winrt::to_string(error.message()));
            }
            const auto retry = std::chrono::steady_clock::now() + kRetryDelay;
            while (!stopToken.stop_requested() && std::chrono::steady_clock::now() < retry)
            {
                std::this_thread::sleep_for(kPollInterval);
            }
        }
    }
}

} // namespace switch2::audio
