#include "capture.h"
#include "console.h"
#include "options.h"
#include "report_statistics.h"
#include "selection.h"
#include "sound_file.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/bluetooth/gatt_info.h"
#include "switch2/bluetooth/scanner.h"
#include "switch2/bluetooth/types.h"
#include "switch2/core/latest_rumble.h"
#include "switch2/protocol/advertisement.h"
#include "switch2/protocol/headset_audio.h"
#include "switch2/protocol/input_report.h"
#include "switch2/protocol/rumble.h"

#include <windows.h>

#include <timeapi.h>

#include <winrt/base.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <map>
#include <memory>
#include <mutex>
#include <print>
#include <ratio>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace switch2::diagnostic
{
namespace
{

using namespace std::chrono_literals;
using bluetooth::ControllerConnection;
using bluetooth::DiscoveredController;
using bluetooth::InputReport;
using tools::Describe;
using tools::HandleCtrlC;
using tools::StopRequested;
using tools::StopSource;

using Result = std::expected<void, std::string>;
using Milliseconds = std::chrono::duration<double, std::milli>;

std::string FormatBytes(std::span<const std::byte> bytes)
{
    std::string text;
    for (const std::byte value : bytes)
    {
        text += std::format(" {:02x}", std::to_integer<unsigned>(value));
    }
    return text;
}

// Far more than a real controller sends in a day, but protects the disk from a fake one.
constexpr std::size_t kMaximumCaptureBytes = std::size_t{1024} * 1024 * 1024;

constexpr std::uint16_t kTestAmplitude = protocol::kMaximumRumbleAmplitude / 10 - 1;
constexpr auto kTestDuration = 500ms;

// Keeps the PC from sleeping during a long capture. This changes no Windows settings.
class KeepAwake
{
  public:
    KeepAwake() : active_(SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED) != 0) {}
    ~KeepAwake()
    {
        if (active_)
        {
            SetThreadExecutionState(ES_CONTINUOUS);
        }
    }
    KeepAwake(const KeepAwake&) = delete;
    KeepAwake& operator=(const KeepAwake&) = delete;
    KeepAwake(KeepAwake&&) = delete;
    KeepAwake& operator=(KeepAwake&&) = delete;

    [[nodiscard]] bool IsActive() const
    {
        return active_;
    }

  private:
    bool active_;
};

// Prints a line whenever a controller appears or changes state, because pairing mode can be brief.
class StatePrinter
{
  public:
    explicit StatePrinter(bluetooth::AddressDisplay display) : display_(display) {}

    void Update(const DiscoveredController& controller)
    {
        const auto kind = controller.advertisement.kind;
        const auto [entry, isNew] = kinds_.try_emplace(controller.address, kind);
        if (!isNew && std::exchange(entry->second, kind) == kind)
        {
            return;
        }
        const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start_;
        std::println("  {:5.1f} s  {}  {}", elapsed.count(),
                     bluetooth::FormatAddress(controller.address, display_),
                     protocol::ToString(kind));
    }

  private:
    bluetooth::AddressDisplay display_;
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
    std::map<std::uint64_t, protocol::AdvertisementKind> kinds_;
};

bluetooth::AddressDisplay AddressDisplayFor(const Options& options)
{
    return options.showAddresses ? bluetooth::AddressDisplay::Full
                                 : bluetooth::AddressDisplay::Redacted;
}

void PrintController(const DiscoveredController& controller, const Options& options)
{
    std::println("  {}  {} [product {:04X}], {} dBm, {}",
                 bluetooth::FormatAddress(controller.address, AddressDisplayFor(options)),
                 protocol::ToString(controller.advertisement.model),
                 controller.advertisement.productId, controller.signalStrengthDbm,
                 protocol::ToString(controller.advertisement.kind));
}

std::expected<std::vector<DiscoveredController>, std::string> FindControllers(
    bluetooth::ScanOptions scan, const Options& options)
{
    scan.onAdvertisement =
        [printer = std::make_shared<StatePrinter>(AddressDisplayFor(options)),
         isReady = std::move(scan.onAdvertisement)](const DiscoveredController& controller) {
            printer->Update(controller);
            return isReady && isReady(controller);
        };
    auto result = bluetooth::ScanForControllers(std::move(scan), StopSource().get_token());
    if (!result)
    {
        return std::unexpected(Describe(result.error()));
    }
    std::println("Found {} controller(s).", result->controllers.size());
    for (const auto& controller : result->controllers)
    {
        PrintController(controller, options);
    }
    if (result->truncated)
    {
        std::println("Warning: more were seen than can be listed. Something nearby may be sending "
                     "fake advertisements.");
    }
    return std::move(result->controllers);
}

std::expected<ControllerConnection, std::string> ConnectToController(const Options& options)
{
    // Only a paired controller looks for this address, so without it pairing mode still works.
    const std::uint64_t ownAddress = bluetooth::AdapterAddress().value_or(0);
    auto scan = tools::ScanUntilReady(tools::IsReadyToConnect, options.device, ownAddress);
    std::println("Hold the controller's sync button until the lights sweep. If it is paired with "
                 "this PC, press any button instead. Waiting up to {}...",
                 std::chrono::duration_cast<std::chrono::seconds>(scan.duration));
    const auto found = FindControllers(std::move(scan), options);
    if (!found)
    {
        return std::unexpected(found.error());
    }
    if (StopRequested())
    {
        return std::unexpected("stopped");
    }
    const auto chosen = tools::ChooseController(*found, options.device, ownAddress);
    if (!chosen)
    {
        return std::unexpected(chosen.error());
    }

    if (!tools::IsReadyToConnect(*chosen, options.device, ownAddress))
    {
        std::println("Warning: this controller is not in pairing mode, so it may not answer.");
    }
    std::println("Connecting...");
    auto connection = ControllerConnection::Open(*chosen, StopSource().get_token());
    if (!connection)
    {
        return std::unexpected(Describe(connection.error()));
    }
    if (connection->IsPairedInWindows())
    {
        std::println("Warning: this controller is paired in Windows Settings. Remove it there if "
                     "the connection is unreliable.");
    }
    if (!connection->FasterLinkAccepted())
    {
        std::println("Warning: Windows refused the faster connection setting.");
    }
    return std::move(*connection);
}

void PrintLinkParameters(const ControllerConnection& connection)
{
    const auto link = connection.CurrentLinkParameters();
    if (!link)
    {
        std::println("Connection interval unavailable ({})", Describe(link.error()));
        return;
    }
    const std::chrono::duration<double, std::milli> interval = link->connectionInterval;
    std::println("Connection interval {:.2f} ms, latency {}", interval.count(),
                 link->peripheralLatency);
}

std::string JoinProperties(const std::vector<std::string>& properties)
{
    std::string result;
    for (const auto& property : properties)
    {
        if (!result.empty())
        {
            result += ", ";
        }
        result += property;
    }
    return result;
}

// Returns false if part of the service could not be listed.
bool PrintService(const bluetooth::GattServiceInfo& service)
{
    bool complete = true;
    std::println("\nService {:#06x} {}", service.handle, service.uuid);
    for (const auto& characteristic : service.characteristics)
    {
        std::println("  Characteristic {:#06x} {} ({})", characteristic.handle, characteristic.uuid,
                     JoinProperties(characteristic.properties));
        for (const auto& descriptor : characteristic.descriptors)
        {
            std::println("    Descriptor {:#06x} {}", descriptor.handle, descriptor.uuid);
        }
        if (characteristic.error)
        {
            std::println("    could not be listed: {}", Describe(*characteristic.error));
            complete = false;
        }
    }
    if (service.error)
    {
        std::println("  could not be listed: {}", Describe(*service.error));
        complete = false;
    }
    return complete;
}

Result Scan(const Options& options)
{
    std::println("Scanning for {}...", options.duration);
    return FindControllers({.duration = options.duration, .onAdvertisement = {}, .settleTime = {}},
                           options)
        .transform([](const auto& /*found*/) {});
}

Result Inspect(const Options& options)
{
    const auto connection = ConnectToController(options);
    if (!connection)
    {
        return std::unexpected(connection.error());
    }
    const auto services = connection->ListServices();
    if (!services)
    {
        return std::unexpected(Describe(services.error()));
    }
    PrintLinkParameters(*connection);

    bool complete = true;
    for (const auto& service : *services)
    {
        complete = PrintService(service) && complete;
    }
    if (connection->WasDisconnected())
    {
        return std::unexpected("the controller disconnected, so the listing may be incomplete");
    }
    if (!complete)
    {
        return std::unexpected("the listing is incomplete");
    }
    return {};
}

struct CaptureFile
{
    std::filesystem::path path;
    std::ofstream stream;
    std::size_t bytesWritten{};

    void Write(const std::string& text)
    {
        stream << text;
        bytesWritten += text.size();
    }

    // Removes a file that holds no reports, so that the same command can be run again.
    void Discard()
    {
        stream.close();
        std::error_code error;
        if (!std::filesystem::remove(path, error))
        {
            std::println("Warning: could not delete the empty file {}", path.string());
        }
    }
};

std::expected<std::unique_ptr<CaptureFile>, std::string> CreateCaptureFile(const Options& options)
{
    auto file = std::make_unique<CaptureFile>();
    file->path = options.output;
    if (file->path.empty())
    {
        const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
        file->path = std::format("{:%Y%m%d-%H%M%S}.capture.csv", now);
    }
    file->stream.open(file->path, std::ios::out | std::ios::binary | std::ios::noreplace);
    if (!file->stream)
    {
        return std::unexpected(
            std::format("could not create '{}'; it may already exist", file->path.string()));
    }
    file->Write(std::format("# switch2-capture 1, report {:02x}\nelapsed_us,length,data\n",
                            std::to_underlying(options.report)));
    std::println("Writing to {}", file->path.string());
    return file;
}

void PrintSummary(const ReportStatistics& statistics, std::size_t dropped)
{

    std::println("{} reports, {:.1f} per second, {} dropped", statistics.Count(),
                 statistics.ReportsPerSecond(), dropped);
    std::println("First report after {:.1f} ms, longest interval {:.1f} ms, {} gap(s) of {} or "
                 "more, {:.1f} ms of silence at the end",
                 Milliseconds(statistics.DelayBeforeFirst()).count(),
                 Milliseconds(statistics.LongestInterval()).count(), statistics.Gaps(),
                 ReportStatistics::kGapThreshold, Milliseconds(statistics.SilenceAtEnd()).count());
}

void PrintPresses(PressTracker& presses, const protocol::CommonInputReport& parsed,
                  std::chrono::steady_clock::duration sinceStart)
{
    if (const auto names = presses.Update(parsed); !names.empty())
    {
        const std::chrono::duration<double> elapsed = sinceStart;
        std::println("  {:5.1f} s  {}", elapsed.count(), names);
    }
}

// Takes reports from the queue, writes them to the file and counts them.
class CaptureRecorder
{
  public:
    // Times in the file count from `start`.
    CaptureRecorder(CaptureFile& file, protocol::InputReportKind kind,
                    std::chrono::steady_clock::time_point start)
        : file_(&file), kind_(kind), start_(start), statistics_(start)
    {
    }

    void Record(const std::vector<InputReport>& reports)
    {
        for (const auto& report : reports)
        {
            statistics_.Add(report.receivedAt);
            file_->Write(FormatReport(report, start_));
            if (kind_ != protocol::InputReportKind::Common)
            {
                motionReports_ += protocol::ProReportHasMotion(report.data) ? 1U : 0U;
                continue;
            }
            if (const auto parsed = protocol::ParseCommonInputReport(report.data); parsed)
            {
                PrintPresses(presses_, *parsed, report.receivedAt - start_);
                motionReports_ += parsed->motion.IsPresent() ? 1U : 0U;
            }
        }
    }

    void Finish(std::chrono::steady_clock::time_point end)
    {
        statistics_.Finish(end);
    }

    [[nodiscard]] const ReportStatistics& Statistics() const
    {
        return statistics_;
    }

    [[nodiscard]] std::size_t MotionReports() const
    {
        return motionReports_;
    }

  private:
    CaptureFile* file_;
    protocol::InputReportKind kind_;
    std::chrono::steady_clock::time_point start_;
    ReportStatistics statistics_;
    PressTracker presses_;
    std::size_t motionReports_{};
};

// Records until the time is up or something ends the capture early.
CaptureEnd RecordUntilEnd(const ControllerConnection& connection, const CaptureFile& file,
                          ReportQueue& queue, CaptureRecorder& recorder,
                          std::chrono::steady_clock::time_point deadline)
{
    while (std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(50ms);
        recorder.Record(queue.TakeAll());
        if (connection.WasDisconnected())
        {
            return CaptureEnd::Disconnected;
        }
        if (StopRequested())
        {
            return CaptureEnd::Stopped;
        }
        if (file.bytesWritten >= kMaximumCaptureBytes)
        {
            return CaptureEnd::FileFull;
        }
        if (!file.stream)
        {
            return CaptureEnd::FileError;
        }
    }
    return CaptureEnd::Completed;
}

void PrintEnd(CaptureEnd end, std::chrono::duration<double> elapsed, std::chrono::seconds planned)
{
    std::println("{} after {:.1f} s of {}",
                 end == CaptureEnd::Completed ? "Finished"
                 : end == CaptureEnd::Stopped ? "Stopped early by Ctrl+C"
                                              : "Ended early",
                 elapsed.count(), planned);
}

Result CaptureTo(CaptureFile& file, ControllerConnection& connection, const Options& options)
{
    // Shared, because the callback may outlive this function by a moment.
    const auto queue = std::make_shared<ReportQueue>();
    // Reports can arrive before StartInput returns, so times in the file count from here.
    const auto fileStart = std::chrono::steady_clock::now();
    const auto started = connection.StartInput(
        options.report, [queue](InputReport report) { queue->Push(std::move(report)); });
    if (!started)
    {
        file.Discard();
        return std::unexpected(Describe(started.error()));
    }
    if (!connection.ReportRateAccepted())
    {
        std::println("Warning: the controller refused the full report rate.");
    }
    const auto captureStart = std::chrono::steady_clock::now();
    std::println("Capturing for {}. Press Ctrl+C to stop early.", options.duration);

    CaptureRecorder recorder(file, options.report, fileStart);
    auto end = RecordUntilEnd(connection, file, *queue, recorder, captureStart + options.duration);
    const auto captureEnd = std::chrono::steady_clock::now();
    if (end != CaptureEnd::Disconnected)
    {
        PrintLinkParameters(connection);
    }
    connection.StopInput();
    recorder.Record(queue->TakeAll());
    recorder.Finish(captureEnd);
    file.stream.flush();
    if (!file.stream)
    {
        end = CaptureEnd::FileError;
    }

    PrintEnd(end, captureEnd - captureStart, options.duration);
    const ReportStatistics& statistics = recorder.Statistics();
    PrintSummary(statistics, queue->Dropped());
    if (options.motion)
    {
        std::println("Motion data in {} of {} reports", recorder.MotionReports(),
                     statistics.Count());
    }
    if (statistics.Count() == 0)
    {
        file.Discard();
    }
    return CheckCapture(end, statistics, queue->Dropped());
}

Result Capture(const Options& options)
{
    auto connection = ConnectToController(options);
    if (!connection)
    {
        return std::unexpected(connection.error());
    }
    if (options.motion)
    {
        std::println("Turning on motion data...");
        if (const auto enabled = connection->Commands().EnableMotion(); !enabled)
        {
            return std::unexpected(Describe(enabled.error()));
        }
        std::println("The controller accepted both commands.");
    }
    const auto created = CreateCaptureFile(options);
    if (!created)
    {
        return std::unexpected(created.error());
    }
    const KeepAwake keepAwake;
    if (!keepAwake.IsActive())
    {
        std::println("Warning: the PC may go to sleep during the capture.");
    }
    return CaptureTo(**created, *connection, options);
}

Result Rumble(const Options& options)
{
    auto connection = ConnectToController(options);
    if (!connection)
    {
        return std::unexpected(connection.error());
    }
    using Reports = core::RumbleSequence;
    Reports sequence;
    const auto send = [&](const protocol::RumbleReport& report) {
        const auto next = std::chrono::steady_clock::now() + Reports::kInterval;
        auto sent = connection->SendRumble(report);
        std::this_thread::sleep_until(next);
        return sent;
    };
    const auto vibrate = [&] {
        const auto report = sequence.Next(protocol::MakeRumble(kTestAmplitude));
        return report ? send(*report) : std::expected<void, bluetooth::BluetoothError>{};
    };

    std::println("Vibrating weakly for {}...", kTestDuration);
    // The first report also looks up the characteristic, which can take half a second.
    auto vibrated = vibrate();
    int reports = 1;
    const auto start = std::chrono::steady_clock::now();
    while (vibrated && !StopRequested() && std::chrono::steady_clock::now() - start < kTestDuration)
    {
        vibrated = vibrate();
        ++reports;
    }
    // Sent even after an error, and repeated because the controller does not confirm them.
    int stops = 0;
    while (const auto report = sequence.Next(protocol::MakeRumble(0)))
    {
        stops += send(*report) ? 1 : 0;
    }
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    std::println("Sent {} rumble and {} of {} stop reports in {:.2f} s.", reports, stops,
                 Reports::kStopReports, elapsed.count());
    // Lets the last reports leave before the link closes.
    std::this_thread::sleep_for(200ms);
    if (!vibrated)
    {
        return std::unexpected(Describe(vibrated.error()));
    }
    if (stops == 0)
    {
        return std::unexpected("could not send the stop report; if the controller still vibrates, "
                               "hold its sync button to turn it off");
    }
    return {};
}

// Watches the input while something else uses the link.
class InputWatch
{
  public:
    void Restart()
    {
        const std::scoped_lock lock(mutex_);
        statistics_ = ReportStatistics(std::chrono::steady_clock::now());
    }

    void Add(const InputReport& report)
    {
        const std::scoped_lock lock(mutex_);
        statistics_.Add(report.receivedAt);
        latest_ = protocol::ParseCommonInputReport(report.data).value_or(latest_);
    }

    void Print(std::string_view when)
    {
        const std::scoped_lock lock(mutex_);
        statistics_.Finish(std::chrono::steady_clock::now());
        std::println("Input {}: {:.0f} reports per second, longest gap {:.1f} ms, {} report(s)",
                     when, statistics_.ReportsPerSecond(),
                     Milliseconds(statistics_.LongestInterval()).count(), statistics_.Count());
    }

    [[nodiscard]] protocol::CommonInputReport Latest() const
    {
        const std::scoped_lock lock(mutex_);
        return latest_;
    }

  private:
    mutable std::mutex mutex_;
    ReportStatistics statistics_{std::chrono::steady_clock::now()};
    protocol::CommonInputReport latest_;
};

// The connection must outlive its use of the watch, which the callback shares.
std::expected<std::shared_ptr<InputWatch>, std::string> WatchInput(ControllerConnection& connection)
{
    auto watch = std::make_shared<InputWatch>();
    const auto started =
        connection.StartInput(protocol::InputReportKind::Common,
                              [watch](const InputReport& report) { watch->Add(report); });
    if (!started)
    {
        return std::unexpected(Describe(started.error()));
    }
    std::this_thread::sleep_for(3s);
    watch->Print("before");
    watch->Restart();
    return watch;
}

Result Battery(const Options& options)
{
    auto connection = ConnectToController(options);
    if (!connection)
    {
        return std::unexpected(connection.error());
    }
    const auto watch = WatchInput(*connection);
    if (!watch)
    {
        return std::unexpected(watch.error());
    }
    constexpr int kReads = 3;
    for (int i = 0; i < kReads && !StopRequested(); ++i)
    {
        const auto start = std::chrono::steady_clock::now();
        const auto report = connection->ReceiveProReport();
        const Milliseconds elapsed = std::chrono::steady_clock::now() - start;
        if (!report)
        {
            return std::unexpected(Describe(report.error()));
        }
        const auto shown = std::span(*report).first(std::min<std::size_t>(report->size(), 12));
        std::println("Received {} bytes in {:.0f} ms:{}", report->size(), elapsed.count(),
                     FormatBytes(shown));
        if (const auto power = protocol::ParsePowerState(*report); power)
        {
            std::println("  Level {} of {}, charging: {}, external power: {}, {} mV", power->level,
                         protocol::PowerState::kFullLevel, power->charging, power->externalPower,
                         (*watch)->Latest().batteryMillivolts);
        }
        else
        {
            std::println("  No usable battery level.");
        }
        (*watch)->Print("while asking");
        (*watch)->Restart();
        std::this_thread::sleep_for(1s);
        (*watch)->Print("afterwards");
        (*watch)->Restart();
    }
    return {};
}

// Windows normally wakes a waiting program only about every 16 ms.
class FineTimer
{
  public:
    FineTimer() : active_(timeBeginPeriod(1) == TIMERR_NOERROR) {}
    ~FineTimer()
    {
        if (active_)
        {
            timeEndPeriod(1);
        }
    }
    FineTimer(const FineTimer&) = delete;
    FineTimer& operator=(const FineTimer&) = delete;
    FineTimer(FineTimer&&) = delete;
    FineTimer& operator=(FineTimer&&) = delete;

  private:
    bool active_;
};

// Returns early if the link fails or a stop is requested.
Result Play(ControllerConnection& connection, std::span<const protocol::HeadsetPacket> packets)
{
    const FineTimer fineTimer;
    std::size_t mostWaiting = 0;
    std::size_t late = 0;
    std::size_t restarts = 0;
    Result result;
    auto next = std::chrono::steady_clock::now();
    const auto send = [&](const protocol::HeadsetWrite& half) {
        std::this_thread::sleep_until(next);
        late += std::chrono::steady_clock::now() - next > 5ms ? 1U : 0U;
        if (const auto sent = connection.SendSound(half); !sent)
        {
            result = std::unexpected(Describe(sent.error()));
        }
        mostWaiting = std::max(mostWaiting, connection.WaitingSounds());
        return result.has_value();
    };
    std::size_t sent = 0;
    for (const auto& packet : packets)
    {
        const auto [first, second] = protocol::SplitHeadsetPacket(packet);
        const auto start = next;
        if (StopRequested() || !send(first))
        {
            break;
        }
        next = start + 5ms;
        if (!send(second))
        {
            break;
        }
        next = start + 20ms;
        // After a long delay, carry on from now instead of sending a burst.
        if (const auto now = std::chrono::steady_clock::now(); now > next + 20ms)
        {
            next = now;
            ++restarts;
        }
        ++sent;
    }
    std::println("Sent {} of {} packets. At most {} half packets waited, {} were over 5 ms late, "
                 "{} restarts.",
                 sent, packets.size(), mostWaiting, late, restarts);
    return result;
}

void PrintSoundCommands()
{
    const auto print = [](std::string_view what, std::span<const std::byte> command) {
        std::println("  {:<22}{}", what, FormatBytes(command));
    };
    std::println("Commands, in this order:");
    print("headphone output on", protocol::MakeSetHeadsetOutput(true));
    print("stable mode", protocol::MakeSetStableHeadsetMode());
    print("48 kHz, 2, 240 bytes", protocol::MakeSetHeadsetFormat());
    std::println("  then the sound, in two parts of {} bytes every 20 ms",
                 protocol::kHeadsetWriteSize);
    print("headphone output off", protocol::MakeSetHeadsetOutput(false));
}

Result PlaySound(const Options& options, std::span<const protocol::HeadsetPacket> packets)
{
    auto connection = ConnectToController(options);
    if (!connection)
    {
        return std::unexpected(connection.error());
    }
    const auto watch = WatchInput(*connection);
    if (!watch)
    {
        return std::unexpected(watch.error());
    }
    PrintLinkParameters(*connection);
    std::println("Headphones reported: {}",
                 (*watch)->Latest().IsPressed(protocol::Button::Headset) ? "yes" : "no");
    if (const auto prepared = connection->PrepareSound(); !prepared)
    {
        return std::unexpected(Describe(prepared.error()));
    }
    if (const auto started = connection->Commands().StartSound(); !started)
    {
        return std::unexpected(Describe(started.error()));
    }
    std::println("Playing...");
    (*watch)->Restart();
    const auto played = Play(*connection, packets);
    (*watch)->Print("while playing");
    if (const auto stopped = connection->Commands().StopSound(); !stopped)
    {
        std::println("Warning: could not turn the headphone output off ({}).",
                     Describe(stopped.error()));
    }
    std::println("Disconnected during the test: {}", connection->WasDisconnected());
    return played;
}

Result Sound(const Options& options)
{
    std::ifstream file(options.sound);
    const auto sound = ReadSoundFile(file);
    if (!sound)
    {
        return std::unexpected(sound.error());
    }
    PrintSoundCommands();
    // Published: the controller needs some silence first, and holds up to 155 ms of sound.
    constexpr std::size_t kSilentPackets = 8;
    constexpr std::size_t kLastPackets = 15;
    std::vector packets(kSilentPackets, protocol::MakeSilentHeadsetPacket());
    packets.insert(packets.end(), sound->begin(), sound->end());
    packets.insert(packets.end(), kLastPackets, protocol::MakeSilentHeadsetPacket());
    std::println("Sound: {} packets, {:.1f} s.", packets.size(),
                 static_cast<double>(packets.size()) * 0.02);
    if (!options.sendSound)
    {
        std::println("Nothing was sent. Add --send to connect and play it.");
        return {};
    }
    return PlaySound(options, packets);
}

Result Pair(const Options& options)
{
    auto connection = ConnectToController(options);
    if (!connection)
    {
        return std::unexpected(connection.error());
    }
    const auto ownAddress = bluetooth::AdapterAddress();
    if (!ownAddress)
    {
        return std::unexpected(Describe(ownAddress.error()));
    }
    const auto printHosts = [&](const std::vector<std::uint64_t>& hosts) {
        std::println("The controller knows {} host address(es).", hosts.size());
        for (const std::uint64_t host : hosts)
        {
            std::println("  {}{}", bluetooth::FormatAddress(host, AddressDisplayFor(options)),
                         host == *ownAddress ? "  (this PC)" : "");
        }
    };
    const auto before = connection->Commands().ReadPairedHosts();
    if (!before)
    {
        return std::unexpected(Describe(before.error()));
    }
    printHosts(*before);
    if (!options.replaceConsole)
    {
        std::println("Nothing was changed. Add --replace-console to pair it with this PC.");
        return {};
    }
    if (StopRequested())
    {
        return std::unexpected("stopped before pairing");
    }
    if (const auto paired = connection->Commands().PairWith(*ownAddress); !paired)
    {
        return std::unexpected(Describe(paired.error()));
    }
    const auto after = connection->Commands().ReadPairedHosts();
    if (!after)
    {
        return std::unexpected("could not check the pairing: " + Describe(after.error()));
    }
    printHosts(*after);
    if (!std::ranges::contains(*after, *ownAddress))
    {
        return std::unexpected("the controller did not store this PC");
    }
    std::println("Paired. Any button should now reconnect the controller to this PC.");
    return {};
}

Result Execute(const Options& options)
{
    try
    {
        switch (options.command)
        {
        case Command::Scan:
            return Scan(options);
        case Command::Inspect:
            return Inspect(options);
        case Command::Capture:
            return Capture(options);
        case Command::Rumble:
            return Rumble(options);
        case Command::Battery:
            return Battery(options);
        case Command::Sound:
            return Sound(options);
        case Command::Pair:
            return Pair(options);
        case Command::Help:
            break;
        }
        return {};
    }
    catch (const winrt::hresult_error& error)
    {
        return std::unexpected(winrt::to_string(error.message()));
    }
}

int RunFromArguments(std::span<const std::string_view> arguments)
{
    const auto options = ParseOptions(arguments);
    if (!options)
    {
        std::println(stderr, "Error: {}\n\n{}", options.error(), kUsage);
        return 2;
    }
    if (options->command == Command::Help)
    {
        std::print("{}", kUsage);
        return 0;
    }

    winrt::init_apartment();
    HandleCtrlC();
    const Result result = Execute(*options);
    if (!result)
    {
        std::println(stderr, "Error: {}", result.error());
        return 1;
    }
    return 0;
}

} // namespace
} // namespace switch2::diagnostic

int main(int argc, char* argv[])
{
    return switch2::tools::RunMain(std::span(argv, static_cast<std::size_t>(argc)),
                                   switch2::diagnostic::RunFromArguments);
}
