#include "controller_session.h"

#include "switch2/common/errors.h"
#include "switch2/common/selection.h"
#include "switch2/sessions/controller_input.h"
#include "switch2/sessions/network.h"
#include "switch2/sessions/server.h"
#include "switch2/sessions/session_settings.h"
#include "switch2/sessions/session_status.h"

#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <thread>
#include <utility>

namespace switch2::sessions
{

std::expected<std::unique_ptr<ControllerSession>, std::string> ControllerSession::Start(
    unsigned number, std::uint64_t address, ControllerSource source)
{
    const auto port = static_cast<std::uint16_t>(kDefaultPort + number - 1);
    auto listener = Listen(port);
    if (!listener)
    {
        return std::unexpected(listener.error());
    }
    SessionSettings settings{
        .port = port, .number = number, .attach = true, .quiet = true, .bluetooth = true};
    // The constructor is private, which std::make_unique cannot use.
    return std::unique_ptr<ControllerSession>(
        new ControllerSession(std::move(settings), {.address = address, .lastByteOnly = false},
                              std::move(*listener), std::move(source)));
}

template <typename Work> std::jthread ControllerSession::Launch(Work work)
{
    return std::jthread([this, work = std::move(work)] {
        // An exception must not leave the thread, because that would end the program.
        try
        {
            if (const std::expected<void, std::string> result = work(); !result)
            {
                link_->status.Report(result.error());
            }
        }
        catch (...)
        {
            link_->status.Report(common::DescribeCurrentException());
        }
        stop_.request_stop();
        --running_;
    });
}

ControllerSession::ControllerSession(SessionSettings settings, common::DeviceSelector device,
                                     Socket listener, ControllerSource source)
    : settings_(std::move(settings)), device_(device), listener_(std::move(listener)),
      bluetooth_(Launch([this, source = std::move(source)] {
          return RunControllerInput(stop_.get_token(), device_, settings_.mode, link_, source);
      }))
{
    try
    {
        server_ = Launch(
            [this] { return ServeClients(listener_, settings_, *link_, stop_.get_token()); });
    }
    catch (...)
    {
        // The destructor will not run, so without this the first thread would never end.
        Stop();
        throw;
    }
}

ControllerSession::~ControllerSession()
{
    Stop();
}

void ControllerSession::Stop()
{
    stop_.request_stop();
}

bool ControllerSession::IsFinished() const
{
    return running_ == 0;
}

SessionView ControllerSession::View() const
{
    auto view = link_->status.View();
    view.stopping = stop_.stop_requested();
    if (link_->wantsSound)
    {
        view.sound = link_->hasHeadphones ? SoundState::On : SoundState::NeedsHeadphones;
    }
    return view;
}

void ControllerSession::SetSound(bool sound)
{
    link_->wantsSound = sound;
}

bool ControllerSession::WantsSound() const
{
    return link_->wantsSound;
}

void ControllerSession::SetVolume(unsigned volume)
{
    link_->volume = volume;
}

} // namespace switch2::sessions
