#include "switch2/sessions/controller_list.h"

#include "switch2/bluetooth/types.h"
#include "switch2/common/selection.h"
#include "switch2/protocol/advertisement.h"
#include "switch2/sessions/saved_controllers.h"
#include "switch2/sessions/session_status.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace switch2::sessions
{
namespace
{

using bluetooth::DiscoveredController;

std::string MakeDisplayName(unsigned number, const std::string& name)
{
    return name.empty() ? DefaultName(number) : name;
}

} // namespace

std::string DisplayName(const ControllerView& controller)
{
    return MakeDisplayName(controller.number, controller.name);
}

ControllerList::ControllerList(std::span<const SavedController> saved)
{
    for (const auto& [number, address, sound, volume, name] : saved)
    {
        if (auto* const entry = Find(number); entry != nullptr)
        {
            *entry = Entry{
                .address = address, .saved = true, .sound = sound, .volume = volume, .name = name};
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

bool ControllerList::SetVolume(unsigned number, unsigned volume)
{
    auto* const entry = Find(number);
    if (entry == nullptr || !*entry)
    {
        return false;
    }
    return std::exchange((*entry)->volume, volume) != volume && (*entry)->saved;
}

unsigned ControllerList::VolumeOf(unsigned number) const
{
    if (number < 1 || number > entries_.size())
    {
        return firstVolume_;
    }
    const auto& entry = entries_.at(number - 1);
    return entry ? entry->volume.value_or(firstVolume_) : firstVolume_;
}

RenameResult ControllerList::SetName(unsigned number, std::string_view name)
{
    auto* const entry = Find(number);
    if (entry == nullptr || !*entry)
    {
        return RenameResult::Unchanged;
    }
    auto clean = CleanName(name);
    if (IsSameName(clean, DefaultName(number)))
    {
        clean.clear();
    }
    const auto isTaken = [&](const std::optional<Entry>& other) {
        return other && &other != entry && !other->deleted && IsSameName(other->name, clean);
    };
    if (!clean.empty() &&
        (IsDefaultNameOfAnother(clean, number) || std::ranges::any_of(entries_, isTaken)))
    {
        return RenameResult::Taken;
    }
    const bool changed = clean != (*entry)->name;
    (*entry)->name = std::move(clean);
    return changed && (*entry)->saved ? RenameResult::Changed : RenameResult::Unchanged;
}

std::string ControllerList::NameOf(unsigned number) const
{
    if (number < 1 || number > entries_.size())
    {
        return MakeDisplayName(number, {});
    }
    const auto& entry = entries_.at(number - 1);
    return MakeDisplayName(number, entry ? entry->name : std::string());
}

void ControllerList::SetFirstVolume(unsigned volume)
{
    firstVolume_ = volume;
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
            saved.push_back({.number = number,
                             .address = entry->address,
                             .sound = entry->sound,
                             .volume = entry->volume,
                             .name = entry->name});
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
    return common::IsReadyToConnect(*entry.seen, std::nullopt, ownAddress)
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
                            .saved = entry->saved,
                            .name = entry->name,
                            .presence = PresenceOf(*entry, ownAddress, now),
                            .sound = entry->sound,
                            .volume = entry->volume.value_or(firstVolume_),
                            .session = entry->session});
        }
    }
    return view;
}

} // namespace switch2::sessions
