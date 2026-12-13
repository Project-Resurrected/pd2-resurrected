#pragma once
#include "stack_split_guest.h"
#include <D2RLPlugin/api.h>
#include <D2RLPlugin/threads.h>

namespace pd2::directsplit {
using Transfer = Result (*)(D2RL::PlayerHandle, const Intent&) noexcept;
void InstallChannel(const D2RL::PluginContext*, const D2RL::ThreadService*, Transfer) noexcept;
bool SendSplit(Intent intent) noexcept;
}
