#include "capture.h"
#include "commands.h"
#include "find_controller.h"
#include "options.h"
#include "report_statistics.h"

#include "switch2/bluetooth/connection.h"
#include "switch2/common/console.h"
#include "switch2/common/errors.h"
#include "switch2/protocol/input_report.h"

#include <windows.h>

#include <chrono>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <memory>
#include <print>
#include <string>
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
using bluetooth::InputReport;
using common::Describe;
using common::StopRequested;

// Far more than a real controller sends in a day, but protects the disk from a fake one.
constexpr std::size_t kMaximumCaptureBytes = std::size_t{1024} * 1024 * 1024;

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

} // namespace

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

} // namespace switch2::diagnostic
