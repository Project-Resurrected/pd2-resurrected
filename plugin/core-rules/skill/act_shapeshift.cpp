// Werewolf, Werebear and Vampire Form survive an act change, as in PD2 (#3385).
//
// 1.13c's act change (D2Game +0x9df40, (game, client); its only caller is the warp +0x9e170 when the target level is in
// another act, so waypoints, portals and NPC travel all reach it) clears the player's transform states. PD2 sends its
// call at +0x9e1f8 to ProjectDiablo.dll 0x10374da0 (legacy PD2.gpr 0x10374d30): the client's player (1.13c +0x4ad10),
// the first of states 140, 139, 176 that still has a stat list (act_shapeshift.h), stats 350/351 of that list, the act
// change, then 1.13c's skill start +0xa19a0 (unit, game, skill, level, 0, 0, 0) when both stats are above 0.
// D2R 93847 and loader 1.4.0 (same bytes): the warp is 0x488180, which calls the act change 0x487d20 (game, client,
// level, tile) only across acts. 0x487d20 frees the transform lists through 0x33ac20 (the states listed at data
// tables +0x468: detach, free, clear the bit). The skill start is SrvSkillDispatch 0x43acb0 (game, unit, skill, level,
// three flags), which checks the player still has the skill and casts srvdo 116 (0x5775b0, SkillDruid.cpp): a fresh
// list lasting auralencalc frames, with 350/351 set again. The act change runs on the server for each player's client,
// so every player in a game keeps their form. No SDK service covers the act change.
#include "common.h"
#include "registry.h"
#include "sig_hook.h"

#include "act_shapeshift.h"

#include <cstdio>
#include <cstring>

namespace {

using d2r::Game;
using d2r::Unit;
using ChangeActFn = void (*)(Game*, void* client, int32_t level, int32_t tile) noexcept;
using ClientPlayerFn = Unit* (*)(void* client, int32_t) noexcept;
using DispatchFn = uint64_t (*)(Game*, Unit*, int32_t, int32_t, int32_t, int32_t, int32_t) noexcept;
ChangeActFn g_changeAct = nullptr;
ClientPlayerFn g_player = nullptr;

// 0x487d20 after its prologue: mov [rbp-0x1d],r9d; mov r12d,r8d; mov r14,rdx; mov rsi,rcx; test rdx,rdx; jne
constexpr const char* ChangeActBody = "44 89 4d e3 45 8b e0 4c 8b f2 48 8b f1 48 85 d2 75 11";
constexpr int ChangeActEntry = -0x27;
// Its client state 5, then (client, 0) -> the player (0x484c90); E8 at +18
constexpr const char* PlayerCall = "ba 05 00 00 00 49 8b ce e8 ?? ?? ?? ?? 33 d2 49 8b ce e8";
constexpr int PlayerCallAt = 18;

void ChangeAct(Game* game, void* client, int32_t level, int32_t tile) noexcept {
	Unit* player = game != nullptr && client != nullptr ? g_player(client, 0) : nullptr;
	pd2::act_form::Form form;
	if (player != nullptr) {
		const uint32_t flag = d2r::DataFlag(game);
		const auto listOf = d2r::Engine<void* (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitStateList);
		const auto statOf = d2r::Engine<int32_t (*)(uint32_t, void*, int32_t, int32_t) noexcept>(d2r::sig::ListStatValue);
		form = pd2::act_form::Capture([&](int32_t state) { return listOf(player, state); },
		                              [&](void* list, int32_t stat) { return statOf(flag, list, stat, 0); });
	}
	g_changeAct(game, client, level, tile);
	if (pd2::act_form::Recast(form)) {
		d2r::Engine<DispatchFn>(d2r::sig::SrvSkillDispatch)(game, player, form.skill, form.level, 0, 0, 0);
	}
}

}  // namespace

auto InstallActShapeshift(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	bool on = d2r::sig::UnitStateList.state == sigscan::State::Ok && d2r::sig::ListStatValue.state == sigscan::State::Ok &&
	          d2r::sig::SrvSkillDispatch.state == sigscan::State::Ok;
	uint64_t at = 0;
	if (on && sigscan::ScanUnique(context->exeBase, PlayerCall, PlayerCallAt, &at) == 1) {
		int32_t rel = 0;
		std::memcpy(&rel, reinterpret_cast<const void*>(context->exeBase + at + 1), sizeof(rel));
		g_player = reinterpret_cast<ClientPlayerFn>(context->exeBase + at + 5 + static_cast<int64_t>(rel));
	}
	// push rbp/rbx/rsi/rdi/r12-r15; lea rbp,[rsp-0x1f]
	constexpr uint8_t Entry[] = {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8d, 0x6c, 0x24, 0xe1};
	on = on && g_player != nullptr &&
	     sigscan::HookBySignature(context, "ActChange", ChangeActBody, ChangeActEntry, Entry, sizeof(Entry), &ChangeAct, &g_changeAct);
	plog::Info("act-shapeshift: form kept across acts %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; act-shapeshift: %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallActShapeshift, 670)
