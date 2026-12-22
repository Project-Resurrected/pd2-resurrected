// core-ui: account whispers through the launcher (#3567): /w, /pm and /r. docs/features/account-whispers.md
#pragma once

#include <D2RLPlugin/api.h>

namespace pd2::whisper {

// At load, before the image gate and the off list: /w, /pm and /r are ours in every mode, on any game image and with the
// part off, so a private message never goes out as ordinary game chat. SDK only.
void Claim(const D2RL::PluginContext* context) noexcept;
void Stop() noexcept;

}  // namespace pd2::whisper
