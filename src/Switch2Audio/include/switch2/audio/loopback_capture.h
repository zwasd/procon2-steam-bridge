#pragma once

#include "switch2/audio/sound_buffer.h"

#include <functional>
#include <stop_token>
#include <string>

namespace switch2::audio
{

// Copies what the PC's default sound device plays into `buffer`, until a stop is requested. Follows
// a change of the default device. The PC keeps playing the sound itself. Nothing is stored.
// Call this on its own thread. `onProblem` gets a message for the user when capturing starts to
// fail; it is then tried again every second.
void CapturePcSound(const std::stop_token& stopToken, SoundBuffer& buffer,
                    const std::function<void(const std::string&)>& onProblem);

} // namespace switch2::audio
