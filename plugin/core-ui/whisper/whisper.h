// core-ui: account whispers, global chat and notices through the launcher (#3567, #3597). docs/features/account-whispers.md
#pragma once

#include <D2RLPlugin/api.h>

namespace pd2::whisper {

// At load, before the image gate and the off list: all the commands are ours in every mode, on any game image and with the
// part off, so a message never goes out as ordinary game chat. SDK only.
void Claim(const D2RL::PluginContext* context) noexcept;
void Stop() noexcept;

}  // namespace pd2::whisper
