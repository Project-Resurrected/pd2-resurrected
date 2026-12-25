#pragma once
#include "d2r.h"

// The HUD's own engine addresses by signature (#1080), resolved after image_gate::Bind; the shared ones are d2r::sig entries.
// The Expected bytes of native_contract.hpp and blood_aura_contract.hpp are still checked at the address found.
// Made with the toolkit's tools/make_signatures.py; the comment is the build 93847 RVA.
namespace BuffPanel::Native::Sig {
using sigscan::Entry;
using sigscan::Kind;
inline Entry InitClientTable{"InitClientTable", "buffhud", Kind::Code, -19, 0, "b9 80 00 00 00 0f 1f 84 00 00 00 00 00"};  // 0x406210
inline Entry GameHandleArray{"GameHandleArray", "buffhud", Kind::Rip, 3, 7, "48 8d 3d ?? ?? ?? ?? 45 8d 66 01"};  // 0x2a9c020
inline Entry UnitListBucket{"UnitListBucket", "buffhud", Kind::Rip, 1, 5, "e8 ?? ?? ?? ?? 4c 8b 7c 24 58 48 85 c0"};  // 0x4925b0
inline Entry FindTopLevelPanel{"FindTopLevelPanel", "buffhud", Kind::Rip, 1, 5, "e8 ?? ?? ?? ?? 48 85 db 74 06 44 38 73 51"};  // 0x846170
inline Entry FindChildWidgetByName{"FindChildWidgetByName", "buffhud", Kind::Code, -15, 0, "48 8b 59 58 48 8b f2"};  // 0x856220
inline Entry CurseStateLookupCall{"CurseStateLookupCall", "buffhud", Kind::Code, 0, 0,
    "e8 ?? ?? ?? ?? 48 8b f8 48 85 c0 0f 84 ?? ?? ?? ?? 48 8b c8 e8 ?? ?? ?? ?? 3b 46 24"};  // 0x433ffc
inline Entry GetGameFromUnit{"GetGameFromUnit", "buffhud", Kind::Rip, 4, 8, "41 8b d8 e8 ?? ?? ?? ?? 48 8b c8 8b d3"};  // 0x48ff00
inline Entry ButtonPressedApply{"ButtonPressedApply", "buffhud", Kind::Code, 0, 0,
    "48 81 c1 80 06 00 00 8b 93 ec 07 00 00 e8 ?? ?? ?? ?? 48 8b cb e8"};  // 0x870209
inline Entry ButtonNormalApply{"ButtonNormalApply", "buffhud", Kind::Code, 5, 0, "40 84 f6 74 ?? 8b 93 e8 07 00 00"};  // 0x870298
inline Entry ButtonLiveFrameSetter{"ButtonLiveFrameSetter", "buffhud", Kind::Rip, 14, 18,
    "48 81 c1 80 06 00 00 8b 93 ec 07 00 00 e8 ?? ?? ?? ?? 48 8b cb e8"};  // 0x859700
inline Entry ButtonRefresh{"ButtonRefresh", "buffhud", Kind::Rip, 22, 26,
    "48 81 c1 80 06 00 00 8b 93 ec 07 00 00 e8 ?? ?? ?? ?? 48 8b cb e8 ?? ?? ?? ??"};  // 0x870460
// ButtonWidget's property table: its initializer writes a member offset five rows later (+0xf0, field +0x10).
inline Entry ButtonNormalFrameDescriptor{"ButtonNormalFrameDescriptor", "buffhud", Kind::Rip, 3, 11 - 0x100,
    "48 c7 05 ?? ?? ?? ?? 18 08 00 00"};  // 0x2535580
inline Entry* const All[]{&InitClientTable, &GameHandleArray, &UnitListBucket, &FindTopLevelPanel, &FindChildWidgetByName,
    &CurseStateLookupCall, &GetGameFromUnit, &ButtonPressedApply, &ButtonNormalApply, &ButtonLiveFrameSetter, &ButtonRefresh,
    &ButtonNormalFrameDescriptor};
} // namespace BuffPanel::Native::Sig
