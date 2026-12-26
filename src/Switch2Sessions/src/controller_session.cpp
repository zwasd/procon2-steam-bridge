#include "controller_session.h"

#include "switch2/common/selection.h"
#include "switch2/sessions/controller_input.h"
#include "switch2/sessions/network.h"
#include "switch2/sessions/server.h"
#include "switch2/sessions/server_options.h"
#include "switch2/sessions/session_status.h"

#include <cstdint>
#include <exception>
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
    const Options options{.port = port,
                          .bluetooth = true,
                          .attach = true,
                          .device =
                              common::DeviceSelector{.address = address, .lastByteOnly = false},
                          .quiet = true,
                          .number = number};
    // The constructor is private, which std::make_unique cannot use.
    return std::unique_ptr<ControllerSession>(
        new ControllerSession(options, std::move(*listener), std::move(source)));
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
        catch (const std::exception& error)
        {
            link_->status.Report(error.what());
        }
        stop_.request_stop();
        --running_;
    });
}

ControllerSession::ControllerSession(const Options& options, Socket listener,
                                     ControllerSource source)
    : options_(options), listener_(std::move(listener)),
      bluetooth_(Launch([this, source = std::move(source)] {
          return RunControllerInput(stop_.get_token(), options_.device, options_.mode, link_,
                                    source);
      })),
      server_(
          Launch([this] { return ServeClients(listener_, options_, *link_, stop_.get_token()); }))
{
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
