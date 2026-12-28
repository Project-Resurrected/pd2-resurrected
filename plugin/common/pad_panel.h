// core-events, core-rules, core-ui, settings-host: D2R's own pieces of the stash's pad open, found by signature (93847 RVAs for
// reference only). core-ui's notice toast (whisper/whisper.cpp) uses its two lookups.
// The Sacrifice Altar (core-events/altar_panel.cpp), Season Challenges (core-rules/alpha/season_challenges.cpp) and the Loot
// Filter (settings-host/plugin.cpp) give their plugin panels pad focus with them. Each panel resolves them at install; any miss
// leaves it without pad focus.
#pragma once

#include "sig.h"

namespace pad_panel {

// 93847: 0x858050, void (panel): the focus manager takes the open panel
inline sigscan::Entry FocusPanel {"PanelFocus", "pad-panel", sigscan::Kind::Code, 0, 0,
                           "40 53 48 83 ec 20 48 8b d9 e8 ?? ?? ?? ?? 48 8b d3 48 8b c8 48 83 c4 20 5b e9 ?? ?? ?? ?? cc cc 48 89 5c 24 10"};
// 93847: 0x846170, void* (name): PanelManager::FetchPanel
inline sigscan::Entry FetchPanel {"PanelFetch", "pad-panel", sigscan::Kind::Code, 0, 0, "48 8b d1 48 8b 0d ?? ?? ?? ?? 48 85 c9 0f 85 ?? ?? ?? ??"};
// 93847: 0x8d540, void (): clears the held movement and button state
inline sigscan::Entry ResetInput {"InputReset", "pad-panel", sigscan::Kind::Code, 0, 0,
                           "8b 0d ?? ?? ?? ?? 33 c0 89 05 ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 88 05 ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 88 05 ?? ?? ?? ?? c7 05 ?? ?? ?? ?? 10 00 00 00 c7 05 ?? ?? ?? ?? 10 00 00 00 e9 ?? ?? ?? ??"};
// 93847: 0x77e10, bool (): the pad is the input in use
inline sigscan::Entry PadMode {"PadMode", "pad-panel", sigscan::Kind::Code, 0, 0, "48 83 ec 28 e8 ?? ?? ?? ?? 80 b8 c8 0d 00 00 00 75 10"};
// 93847: 0x857c00, void (panel): clears the panel's focus (the UI switcher does it to the old panel)
inline sigscan::Entry ClearFocus {"PanelFocusClear", "pad-panel", sigscan::Kind::Code, 0, 0,
                           "40 53 48 83 ec 20 48 8b d9 e8 ?? ?? ?? ?? 48 8b d3 48 8b c8 48 83 c4 20 5b e9 ?? ?? ?? ?? cc cc 48 89 5c 24 08 48 89 74 24 10 57 48 83 ec 20 49 8b f8"};
// 93847: 0x846020, void* (): the focus manager; its +0x198 is the focused panel
inline sigscan::Entry FocusManager {"FocusManager", "pad-panel", sigscan::Kind::Code, 0, 0,
                             "48 83 ec 28 48 8b 05 ?? ?? ?? ?? 48 85 c0 75 1a 48 8d 4c 24 30 88 44 24 30 e8 ?? ?? ?? ?? 84 c0 74 01 cc 48 8b 05 ?? ?? ?? ?? 48 8b 80 d0 00 00 00"};
// 93847: 0x1f5d60 (overlay), 0x1f5a80 (overlay, legend): the ControllerOverlay's refresh calls
inline sigscan::Entry OverlayB {"OverlayB", "pad-panel", sigscan::Kind::Code, 0, 0, "40 56 57 41 57 48 83 ec 20 48 8b f1"};
inline sigscan::Entry OverlayC {"OverlayC", "pad-panel", sigscan::Kind::Code, 0, 0,
                         "40 55 57 41 56 48 8b ec 48 81 ec 80 00 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 45 f8"};
// 93847: 0x868230, void (focus manager, widget): focuses the widget and its panel
inline sigscan::Entry FocusWidget {"WidgetFocus", "pad-panel", sigscan::Kind::Code, 0, 0,
                            "48 89 5c 24 18 56 48 83 ec 20 48 8b da 48 8b f1 48 85 d2 75 1e 48 8d 4c 24 38 88 54 24 38 e8 ?? ?? ?? ?? 84 c0 74 43 cc"};
// 93847: 0x855c90, void* (widget, name): the named child widget, searched down the tree
inline sigscan::Entry FindChild {"WidgetFind", "pad-panel", sigscan::Kind::Code, 0, 0,
                          "40 53 55 56 57 41 54 48 83 ec 20 4c 89 7c 24 68 48 8b f2 48 8b f9 e8 ?? ?? ?? ?? 44 0f b6 80 18 01 00 00"};
// 93847: 0x8460d0, bool (): the message being dispatched is already handled
inline sigscan::Entry MessageHandled {"MessageHandled", "pad-panel", sigscan::Kind::Code, 0, 0,
                               "48 8b 05 ?? ?? ?? ?? 48 85 c0 74 08 0f b6 80 b8 00 00 00 c3 c3"};
// 93847: 0x843fc0, void (): marks the message being dispatched handled
inline sigscan::Entry MarkHandled {"MessageMarkHandled", "pad-panel", sigscan::Kind::Code, 0, 0,
                            "48 8b 05 ?? ?? ?? ?? 48 85 c0 74 07 c6 80 b8 00 00 00 01 c3"};

}  // namespace pad_panel
