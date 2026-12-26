#include "controller_manager.h"

#include "battery_warning.h"
#include "console.h"
#include "controller_input.h"
#include "controller_list.h"
#include "controller_session.h"
#include "network.h"
#include "saved_controllers.h"
#include "saved_volume.h"
#include "session_status.h"
#include "usbip_client.h"
#include "wanted_controllers.h"

#include "switch2/audio/volume.h"
#include "switch2/bluetooth/scanner.h"
#include "switch2/bluetooth/types.h"

#include <winrt/base.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <exception>
#include <expected>
#include <format>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace switch2::emulation
{
namespace
{

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

// Shared between the scanning thread, Windows' callbacks, the sessions and the manager.
struct Shared
{
    explicit Shared(std::span<const SavedController> saved) : list(saved) {}

    WantedControllers wanted; // Has its own lock.
    std::mutex mutex;         // For the rest.
    ControllerList list;
    std::uint64_t ownAddress{};
    std::string problem;
};

void SetProblem(Shared& shared, std::string problem)
{
    const std::scoped_lock lock(shared.mutex);
    shared.problem = std::move(problem);
}

void UpdateOwnAddress(Shared& shared)
{
    const std::uint64_t address = bluetooth::AdapterAddress().value_or(0);
    shared.wanted.SetOwnAddress(address);
    const std::scoped_lock lock(shared.mutex);
    shared.ownAddress = address;
}

// Repeats short scans while one is needed, so that turning Bluetooth on or changing the adapter is
// noticed.
void ScanRepeatedly(const std::stop_token& stopToken, const std::shared_ptr<Shared>& shared)
{
    winrt::init_apartment();
    while (!stopToken.stop_requested())
    {
        if (!shared->wanted.NeedsScan(Clock::now()))
        {
            std::this_thread::sleep_for(50ms);
            continue;
        }
        UpdateOwnAddress(*shared);
        const auto found = bluetooth::ScanForControllers(
            {.duration = 30s,
             .onAdvertisement =
                 [shared](const bluetooth::DiscoveredController& controller) {
                     {
                         const std::scoped_lock lock(shared->mutex);
                         shared->list.Add(controller, Clock::now());
                         shared->problem.clear();
                     }
                     return shared->wanted.Report(controller);
                 },
             .isNeeded = [shared] { return shared->wanted.NeedsScan(Clock::now()); }},
            stopToken);
        SetProblem(*shared, found ? std::string() : tools::Describe(found.error()));
        const auto retry = Clock::now() + (found ? 0s : 2s);
        while (!stopToken.stop_requested() && Clock::now() < retry)
        {
            std::this_thread::sleep_for(50ms);
        }
    }
}

// An exception must not leave the thread, because that would end the program.
void Scan(const std::stop_token& stopToken, const std::shared_ptr<Shared>& shared)
{
    try
    {
        ScanRepeatedly(stopToken, shared);
    }
    catch (const winrt::hresult_error& error)
    {
        SetProblem(*shared, "Bluetooth stopped, so restart this program: " +
                                winrt::to_string(error.message()));
    }
    catch (const std::exception& error)
    {
        SetProblem(*shared,
                   std::string("Bluetooth stopped, so restart this program: ") + error.what());
    }
}

ControllerSource SharedScan(const std::shared_ptr<Shared>& shared, std::uint64_t address)
{
    return {.find = [shared, address](const std::stop_token& stopToken, const auto& /*device*/)
                -> std::expected<std::optional<bluetooth::DiscoveredController>, std::string> {
                while (!stopToken.stop_requested())
                {
                    if (auto found = shared->wanted.Find(address); found)
                    {
                        return found;
                    }
                    std::this_thread::sleep_for(50ms);
                }
                shared->wanted.Release(address);
                return std::nullopt;
            },
            .connected = [shared, address] { shared->wanted.SetConnected(address); },
            .ended = [shared, address] { shared->wanted.Release(address); }};
}

} // namespace

struct ControllerManager::Impl
{
    Impl(Notify notifyUser, std::expected<std::vector<SavedController>, std::string> saved)
        : notify(std::move(notifyUser)), message(saved.error_or("")),
          shared(std::make_shared<Shared>(saved.value_or(std::vector<SavedController>{})))
    {
    }

    [[nodiscard]] std::unique_ptr<ControllerSession>& SessionOf(unsigned number)
    {
        return sessions.at(number - 1);
    }
    void WarnAboutBattery(unsigned number, const SessionView& view);
    void Store();

    Winsock winsock;
    Notify notify;
    std::string message;
    unsigned volume{LoadVolume(audio::kMaximumVolume, audio::kDefaultVolume)};
    std::array<BatteryWarning, kMaximumControllers> batteryWarnings;
    std::shared_ptr<Shared> shared;
    std::jthread scanner;
    // Last, so that they end before what they use.
    std::array<std::unique_ptr<ControllerSession>, kMaximumControllers> sessions;
};

std::expected<std::unique_ptr<ControllerManager>, std::string> ControllerManager::Start(
    Notify notify)
{
    if (const auto client = FindUsbipClient(); !client)
    {
        return std::unexpected(client.error());
    }
    auto impl = std::make_unique<Impl>(std::move(notify), LoadControllers());
    if (!impl->winsock.IsReady())
    {
        return std::unexpected("Windows networking is unavailable");
    }
    impl->scanner = std::jthread(
        [shared = impl->shared](const std::stop_token& stopToken) { Scan(stopToken, shared); });
    // The constructor is private, which std::make_unique cannot use.
    return std::unique_ptr<ControllerManager>(new ControllerManager(std::move(impl)));
}

ControllerManager::ControllerManager(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

ControllerManager::~ControllerManager()
{
    // All at once, because each destructor waits.
    for (const auto& session : impl_->sessions)
    {
        if (session)
        {
            session->Stop();
        }
    }
}

void ControllerManager::ToggleSound(unsigned number)
{
    if (const auto& session = impl_->SessionOf(number);
        session && session->View().state == SessionState::Connected)
    {
        const bool sound = !session->WantsSound();
        session->SetSound(sound);
        bool changed = false;
        {
            const std::scoped_lock lock(impl_->shared->mutex);
            changed = impl_->shared->list.SetSound(number, sound);
        }
        if (changed)
        {
            impl_->Store();
        }
        return;
    }
    impl_->message = std::format("Controller {} is not connected", number);
}

void ControllerManager::SetVolume(unsigned volume)
{
    volume = std::min(volume, audio::kMaximumVolume);
    if (volume == impl_->volume)
    {
        return;
    }
    impl_->volume = volume;
    if (const auto stored = SaveVolume(volume); !stored)
    {
        impl_->message = stored.error();
    }
    for (const auto& session : impl_->sessions)
    {
        if (session)
        {
            session->SetVolume(volume);
        }
    }
}

void ControllerManager::ToggleSearch()
{
    impl_->shared->wanted.ToggleSearch(Clock::now());
}

void ControllerManager::Toggle(unsigned number)
{
    auto& session = impl_->SessionOf(number);
    if (session)
    {
        session->Stop();
        return;
    }
    const auto& shared = impl_->shared;
    const std::scoped_lock lock(shared->mutex);
    const auto address = shared->list.AddressOf(number);
    if (!address)
    {
        return;
    }
    auto started = ControllerSession::Start(number, *address, SharedScan(shared, *address));
    if (!started)
    {
        impl_->message = std::format("Controller {}: {}", number, started.error());
        return;
    }
    session = std::move(*started);
    session->SetVolume(impl_->volume);
    session->SetSound(shared->list.WantsSound(number));
    // At once, so that the list cannot give its number to another controller.
    shared->list.SetSession(number, session->View());
}

void ControllerManager::Delete(unsigned number)
{
    if (const auto& session = impl_->SessionOf(number); session)
    {
        session->Stop();
    }
    bool changed = false;
    {
        const std::scoped_lock lock(impl_->shared->mutex);
        changed = impl_->shared->list.Delete(number);
    }
    if (changed)
    {
        impl_->message = std::format("Controller {} deleted", number);
        impl_->Store();
    }
}

void ControllerManager::Impl::Store()
{
    const auto saved = [this] {
        const std::scoped_lock lock(shared->mutex);
        return shared->list.Saved();
    }();
    if (const auto stored = SaveControllers(saved); !stored)
    {
        message = stored.error();
    }
}

void ControllerManager::Impl::WarnAboutBattery(unsigned number, const SessionView& view)
{
    if (view.state == SessionState::Connected && view.power &&
        batteryWarnings.at(number - 1).Update(view.power))
    {
        notify(std::format("Controller {} battery: {}%", number, BatteryPercent(*view.power)),
               "Charge it soon.");
    }
}

void ControllerManager::Update()
{
    bool changed = false;
    for (unsigned number = 1; number <= kMaximumControllers; ++number)
    {
        auto& session = impl_->SessionOf(number);
        if (!session)
        {
            continue;
        }
        const bool finished = session->IsFinished();
        const auto view = session->View();
        if (!finished)
        {
            impl_->WarnAboutBattery(number, view);
        }
        const std::scoped_lock lock(impl_->shared->mutex);
        auto& list = impl_->shared->list;
        if (finished)
        {
            if (!view.problem.empty())
            {
                impl_->message = std::format("Controller {}: {}", number, view.problem);
            }
            list.SetSession(number, std::nullopt);
            session.reset();
            impl_->batteryWarnings.at(number - 1) = {}; // The next one may be another controller.
            continue;
        }
        list.SetSession(number, view);
        if (view.state == SessionState::Connected && list.Save(number))
        {
            changed = true;
        }
    }
    if (changed)
    {
        impl_->Store();
    }
}

std::string ControllerManager::TakeMessage()
{
    return std::exchange(impl_->message, {});
}

unsigned ControllerManager::Volume() const
{
    return impl_->volume;
}

ControllerManager::Overview ControllerManager::View() const
{
    const auto now = Clock::now();
    const auto search = impl_->shared->wanted.Search(now);
    const std::scoped_lock lock(impl_->shared->mutex);
    return {.controllers = impl_->shared->list.View(impl_->shared->ownAddress, now),
            .problem = impl_->shared->problem,
            .search = search,
            .volume = impl_->volume,
            .maximumVolume = audio::kMaximumVolume};
}

std::string ControllerManager::FormatPage(const PageState& page) const
{
    const auto now = Clock::now();
    const auto search = impl_->shared->wanted.Search(now);
    const std::scoped_lock lock(impl_->shared->mutex);
    return impl_->shared->list.Format({.ownAddress = impl_->shared->ownAddress,
                                       .problem = impl_->shared->problem,
                                       .message = page.message,
                                       .nextKey = page.nextKey,
                                       .selected = page.selected,
                                       .details = page.details,
                                       .search = search,
                                       .volume = impl_->volume,
                                       .maximumVolume = audio::kMaximumVolume},
                                      now);
}

} // namespace switch2::emulation
