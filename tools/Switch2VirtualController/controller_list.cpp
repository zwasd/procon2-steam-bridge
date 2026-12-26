#include "controller_list.h"

#include "battery_warning.h"
#include "saved_controllers.h"
#include "selection.h"
#include "session_status.h"
#include "wanted_controllers.h"

#include "switch2/bluetooth/types.h"
#include "switch2/protocol/advertisement.h"
#include "switch2/protocol/input_report.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <optional>
#include <ratio>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace switch2::emulation
{
namespace
{

using bluetooth::DiscoveredController;

constexpr std::string_view kGreen = "\x1b[92m";
constexpr std::string_view kYellow = "\x1b[93m";
constexpr std::string_view kRed = "\x1b[91m";
constexpr std::string_view kCyan = "\x1b[96m";
constexpr std::string_view kGrey = "\x1b[90m";
constexpr std::string_view kPlain = "\x1b[0m";

constexpr std::string_view kFilledDot = "\u25CF";
constexpr std::string_view kEmptyDot = "\u25CB";

struct Appearance
{
    std::string_view colour;
    std::string_view mark;
    std::string_view text;
};

std::string_view MovingMark(ControllerList::Clock::time_point now)
{
    static constexpr std::array<std::string_view, 4> kMarks{"|", "/", "-", "\\"};
    constexpr std::chrono::milliseconds kStep{150};
    return kMarks.at(static_cast<std::size_t>(now.time_since_epoch() / kStep) % kMarks.size());
}

Appearance Describe(const SessionView& session, ControllerList::Clock::time_point now)
{
    if (session.stopping)
    {
        return {.colour = kYellow, .mark = MovingMark(now), .text = "disconnecting"};
    }
    switch (session.state)
    {
    case SessionState::Connected:
        return {.colour = kGreen,
                .mark = kFilledDot,
                .text = session.attached ? "CONNECTED" : "CONNECTED, but not in Steam yet"};
    case SessionState::Connecting:
        return {.colour = kYellow, .mark = MovingMark(now), .text = "connecting"};
    case SessionState::Waiting:
        break;
    }
    return {.colour = kYellow,
            .mark = MovingMark(now),
            .text = session.attached
                        ? "CONNECTION LOST: hold its sync button until the lights sweep"
                        : "WAITING: hold its sync button until the lights sweep"};
}

// Nothing unless it is connected, because an older level may be wrong.
std::optional<protocol::PowerState> CurrentPower(const std::optional<SessionView>& session)
{
    return session && session->state == SessionState::Connected ? session->power : std::nullopt;
}

std::string_view Describe(SoundState sound)
{
    switch (sound)
    {
    case SoundState::On:
        return "headphone sound on";
    case SoundState::NeedsHeadphones:
        return "sound: plug in wired headphones";
    case SoundState::Off:
        break;
    }
    return "off";
}

bool PlaysSound(const SessionView& session)
{
    return session.state == SessionState::Connected && !session.stopping &&
           session.sound != SoundState::Off;
}

std::string_view DescribeSignal(int decibels)
{
    constexpr int kStrong = -60;
    constexpr int kMedium = -75;
    if (decibels >= kStrong)
    {
        return "strong signal";
    }
    return decibels >= kMedium ? "medium signal" : "weak signal";
}

} // namespace

unsigned KeepSelection(std::span<const ControllerView> view, unsigned selected)
{
    if (view.empty())
    {
        return 0;
    }
    const auto next = std::ranges::lower_bound(view, selected, {}, &ControllerView::number);
    return next == view.end() ? view.back().number : next->number;
}

unsigned MoveSelection(std::span<const ControllerView> view, unsigned selected, bool down)
{
    if (view.empty())
    {
        return 0;
    }
    if (down)
    {
        const auto next = std::ranges::upper_bound(view, selected, {}, &ControllerView::number);
        return next == view.end() ? view.front().number : next->number;
    }
    const auto here = std::ranges::lower_bound(view, selected, {}, &ControllerView::number);
    return here == view.begin() ? view.back().number : std::prev(here)->number;
}

ControllerList::ControllerList(std::span<const SavedController> saved)
{
    for (const auto& [number, address, sound] : saved)
    {
        if (auto* const entry = Find(number); entry != nullptr)
        {
            *entry = Entry{.address = address, .saved = true, .sound = sound};
        }
    }
}

std::optional<ControllerList::Entry>* ControllerList::Find(unsigned number)
{
    return number >= 1 && number <= entries_.size() ? &entries_.at(number - 1) : nullptr;
}

void ControllerList::Add(const DiscoveredController& controller, Clock::time_point now)
{
    if (controller.advertisement.model != protocol::ControllerModel::ProController2)
    {
        return;
    }
    for (auto& entry : entries_)
    {
        if (entry && entry->address == controller.address)
        {
            entry->seen = controller;
            entry->lastSeen = now;
            return;
        }
    }
    const auto unused = std::ranges::find_if(entries_, [now](const auto& entry) {
        return !entry || (!entry->saved && !entry->session && now - entry->lastSeen > kKeepTime);
    });
    if (unused != entries_.end())
    {
        *unused = Entry{.address = controller.address, .seen = controller, .lastSeen = now};
    }
}

std::optional<std::uint64_t> ControllerList::AddressOf(unsigned number) const
{
    if (number < 1 || number > entries_.size())
    {
        return std::nullopt;
    }
    return entries_.at(number - 1).transform([](const Entry& entry) { return entry.address; });
}

void ControllerList::SetSession(unsigned number, std::optional<SessionView> session)
{
    auto* const entry = Find(number);
    if (entry == nullptr || !*entry)
    {
        return;
    }
    (*entry)->session = std::move(session);
    if ((*entry)->deleted && !(*entry)->session)
    {
        entry->reset();
    }
}

bool ControllerList::Save(unsigned number)
{
    auto* const entry = Find(number);
    if (entry == nullptr || !*entry || (*entry)->deleted)
    {
        return false;
    }
    return !std::exchange((*entry)->saved, true);
}

bool ControllerList::SetSound(unsigned number, bool sound)
{
    auto* const entry = Find(number);
    if (entry == nullptr || !*entry)
    {
        return false;
    }
    return std::exchange((*entry)->sound, sound) != sound && (*entry)->saved;
}

bool ControllerList::WantsSound(unsigned number) const
{
    if (number < 1 || number > entries_.size())
    {
        return false;
    }
    const auto& entry = entries_.at(number - 1);
    return entry && entry->sound;
}

bool ControllerList::Delete(unsigned number)
{
    auto* const entry = Find(number);
    if (entry == nullptr || !*entry)
    {
        return false;
    }
    const bool wasSaved = std::exchange((*entry)->saved, false);
    (*entry)->deleted = true;
    if (!(*entry)->session)
    {
        entry->reset();
    }
    return wasSaved;
}

std::vector<SavedController> ControllerList::Saved() const
{
    std::vector<SavedController> saved;
    for (unsigned number = 1; number <= entries_.size(); ++number)
    {
        if (const auto& entry = entries_.at(number - 1); entry && entry->saved)
        {
            saved.push_back({.number = number, .address = entry->address, .sound = entry->sound});
        }
    }
    return saved;
}

Presence ControllerList::PresenceOf(const Entry& entry, std::uint64_t ownAddress,
                                    Clock::time_point now)
{
    if (!entry.seen || now - entry.lastSeen > kReadyTime)
    {
        return Presence::Away;
    }
    return tools::IsReadyToConnect(*entry.seen, std::nullopt, ownAddress)
               ? Presence::Ready
               : Presence::LooksForAnother;
}

std::vector<ControllerView> ControllerList::View(std::uint64_t ownAddress,
                                                 Clock::time_point now) const
{
    std::vector<ControllerView> view;
    for (unsigned number = 1; number <= entries_.size(); ++number)
    {
        if (const auto& entry = entries_.at(number - 1); entry)
        {
            view.push_back({.number = number,
                            .address = entry->address,
                            .presence = PresenceOf(*entry, ownAddress, now),
                            .session = entry->session});
        }
    }
    return view;
}

std::string ControllerList::FormatEntry(const Entry& entry, unsigned number,
                                        const Surroundings& surroundings, Clock::time_point now)
{
    const auto presence = PresenceOf(entry, surroundings.ownAddress, now);
    // Without a search it could be nearby, but nothing would have noticed.
    const bool isSearching = surroundings.search != SearchState::Off;
    Appearance look{
        .colour = kGrey, .mark = kEmptyDot, .text = isSearching ? "not nearby" : "not connected"};
    if (entry.session)
    {
        look = Describe(*entry.session, now);
    }
    else if (presence == Presence::Ready)
    {
        look = {.colour = kPlain, .mark = kEmptyDot, .text = "ready"};
    }
    else if (presence == Presence::LooksForAnother)
    {
        look.text = "looking for another console or PC";
    }
    auto text = std::format(
        "{} {}{}  {}{} {}  {}{}", number == surroundings.selected ? std::format("{}>", kCyan) : " ",
        number, kPlain, look.colour, look.mark,
        bluetooth::FormatAddress(entry.address, bluetooth::AddressDisplay::Full), look.text,
        kPlain);
    if (entry.seen && presence != Presence::Away && !entry.session)
    {
        text += std::format(", {}", DescribeSignal(entry.seen->signalStrengthDbm));
    }
    const auto power = CurrentPower(entry.session);
    const bool isLow = power && IsBatteryLow(*power);
    if (power)
    {
        text += std::format("  {}Battery: {}%{}", isLow ? kRed : kPlain, BatteryPercent(*power),
                            kPlain);
    }
    if (entry.session && PlaysSound(*entry.session))
    {
        text += std::format("  {}", Describe(entry.session->sound));
    }
    text += entry.saved ? "  (saved)\n" : "\n";
    if (isLow)
    {
        text += std::format("       {}Battery low: charge this controller soon{}\n", kRed, kPlain);
    }
    if (entry.session && !entry.session->problem.empty())
    {
        text += std::format("       {}{}{}\n", kRed, entry.session->problem, kPlain);
    }
    return text;
}

std::string ControllerList::Format(const Surroundings& surroundings, Clock::time_point now) const
{
    std::string text = "Switch2Windows: use Switch 2 Pro Controllers in Steam\n\n";
    if (!surroundings.problem.empty())
    {
        text +=
            std::format("{}Problem: {}. Trying again.{}\n\n", kRed, surroundings.problem, kPlain);
    }
    bool any = false;
    bool full = true;
    for (unsigned number = 1; number <= entries_.size(); ++number)
    {
        if (const auto& entry = entries_.at(number - 1); entry)
        {
            text += FormatEntry(*entry, number, surroundings, now);
            any = true;
        }
        else
        {
            full = false;
        }
    }
    if (!any)
    {
        text +=
            std::format("  {}{} Looking for controllers...{}\n", kYellow, MovingMark(now), kPlain);
    }
    if (surroundings.search == SearchState::Requested)
    {
        text += std::format("\n  {}{} Searching for more controllers...{}\n", kYellow,
                            MovingMark(now), kPlain);
    }
    if (full)
    {
        text += "\nThe list is full. Delete a controller to make room for another.\n";
    }
    else if (surroundings.search == SearchState::Off)
    {
        text += "\nNot searching. To add a controller, press S.\n";
    }
    else
    {
        text += "\nTo add a controller, hold its sync button until the lights sweep.\n";
    }
    if (!surroundings.message.empty())
    {
        text += std::format("{}{}.{}\n", kYellow, surroundings.message, kPlain);
    }
    if (const auto number = surroundings.details; number >= 1 && number <= entries_.size())
    {
        if (const auto& entry = entries_.at(number - 1); entry)
        {
            text += FormatDetails(*entry, number, now);
        }
    }
    return text + FormatKeys(surroundings, any);
}

std::string ControllerList::FormatDetails(const Entry& entry, unsigned number,
                                          Clock::time_point now)
{
    auto text = std::format(
        "\nController {}\n"
        "  Model       Switch 2 Pro Controller\n"
        "  Address     {}\n"
        "  Saved       {}\n",
        number, bluetooth::FormatAddress(entry.address, bluetooth::AddressDisplay::Full),
        entry.saved ? "yes" : "no");
    if (!entry.session || entry.session->state != SessionState::Connected)
    {
        if (entry.seen && now - entry.lastSeen <= kReadyTime)
        {
            text += std::format("  Signal      {} dBm\n", entry.seen->signalStrengthDbm);
        }
        return text + "  Connect it to see its battery and firmware.\n";
    }
    const auto& session = *entry.session;
    text +=
        std::format("  Firmware    {}\n", session.firmware.empty() ? "unknown" : session.firmware);
    if (session.power)
    {
        text += std::format("  Battery     {}%{}\n", BatteryPercent(*session.power),
                            session.power->charging ? ", charging" : "");
    }
    if (session.batteryMillivolts > 0)
    {
        text += std::format("  Voltage     {:.2f} V\n", session.batteryMillivolts / 1000.0);
    }
    if (session.reportsPerSecond > 0)
    {
        text += std::format("  Input       {} reports per second\n", session.reportsPerSecond);
    }
    if (session.longestGap > std::chrono::microseconds::zero())
    {
        text += std::format("  Longest gap {:.1f} ms\n",
                            std::chrono::duration<double, std::milli>(session.longestGap).count());
    }
    if (session.averageDelay > std::chrono::microseconds::zero())
    {
        text +=
            std::format("  App delay   {:.2f} ms\n",
                        std::chrono::duration<double, std::milli>(session.averageDelay).count());
    }
    return text + std::format("  In Steam    {}\n", session.attached ? "yes" : "not yet");
}

std::string ControllerList::FormatKeys(const Surroundings& surroundings, bool any) const
{
    switch (surroundings.nextKey)
    {
    case NextKey::Deletes:
        return "\nDelete which one? Press its number, or Enter for the marked one. Any other key "
               "cancels.\n";
    case NextKey::ShowsInformation:
        return "\nInformation about which one? Press its number, or Enter for the marked one. Any "
               "other key closes it.\n";
    case NextKey::TogglesSound:
        return "\nPlay this PC's sound through the headphone jack of which one? Press its number, "
               "or Enter for the marked one.\nPick it again to stop. Any other key cancels.\n";
    case NextKey::Toggles:
        break;
    }
    if (!any)
    {
        return "\nQ: quit\n";
    }
    std::string text;
    if (std::ranges::any_of(entries_, [](const auto& entry) {
            return entry && entry->session && PlaysSound(*entry->session);
        }))
    {
        text += std::format("\nHeadphone volume: {} of {}   -: quieter   +: louder\n",
                            surroundings.volume, surroundings.maximumVolume);
    }
    text += "\nUp or Down, then Enter, or a number: connect or disconnect\nI: information   D: "
            "delete   ";
    if (std::ranges::any_of(entries_, [](const auto& entry) {
            return entry && entry->session && entry->session->state == SessionState::Connected;
        }))
    {
        text += "H: headphone sound   ";
    }
    if (surroundings.search != SearchState::Automatic)
    {
        text += surroundings.search == SearchState::Off ? "S: search   " : "S: stop searching   ";
    }
    return text + "Q: quit\n";
}

} // namespace switch2::emulation
