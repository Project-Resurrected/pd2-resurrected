// The client half of D2R's Chronicle rewards in the Cosmetics tab (chronicle.h). No hook: it calls the four D2R
// functions D2RCore 1.4.0's own reward restore calls (ReceiveChronicleUpdateWithRewardRestore, D2RCore.dll 0x9ffd60),
// found by signature. The server's 0x65 handler (D2RCore 0x43de60) checks Chronicle completion again, so a client
// request can never grant a reward.
#include "chronicle.h"

#include "../character_time.h"
#include "../chat_commands.h"
#include "log.h"
#include "cosmetic_aura.h"
#include "pd2_engine.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>

namespace pd2::chronicle {

namespace {

using d2r::Unit;
using persistence::AuraChoice;
using persistence::FootstepsChoice;
using persistence::PortalChoice;

// 1.4.0 (image 0x69a774a9) RVAs in comments. (name, int* out) -> found; (name, value) -> stored.
sigscan::Entry SettingGet {"ChronicleSettingGet", "chronicle", sigscan::Kind::Code, 0, 0,
                           "48 89 5c 24 20 56 48 83 ec 60 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 44 24 50 48 8b f2 48 8b d9 48 85 c9 74 ?? 48 85 d2 74 ?? 80 3d ?? ?? ?? ?? 00"};  // 0xa07480
sigscan::Entry SettingSet {"ChronicleSettingSet", "chronicle", sigscan::Kind::Code, 0, 0,
                           "40 55 41 56 48 8b ec 48 83 ec 78 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 45 e0 44 8b f2 48 85 c9 74 ?? 80 3d ?? ?? ?? ?? 00"};  // 0xa07d10
// (packet, size): a client command to the server
sigscan::Entry SendToServer {"ClientSendToServer", "chronicle", sigscan::Kind::Code, 0, 0,
                             "48 89 5c 24 18 55 56 57 48 81 ec 30 02 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 84 24 20 02 00 00 48 63 ea 48 8b d9 e8"};  // 0xee2a0
// (player data + 0x220, category) -> the completed fraction of that Chronicle category
sigscan::Entry Completion {"ChronicleCompletion", "chronicle", sigscan::Kind::Code, 0, 0,
                           "48 89 5c 24 08 55 56 57 48 83 ec 20 44 0f b6 c2 48 8b f9 84 d2 0f 84 ?? ?? ?? ?? 41 83 e8 01 0f 84"};  // 0x3d8870
sigscan::Entry* const Own[] = {&SettingGet, &SettingSet, &SendToServer, &Completion};
constexpr int ChronicleData = 0x220;  // in the player's unit data, as D2RCore's restore reads it

std::atomic<bool> g_ready {false};
Mirror g_backlight, g_portal, g_footsteps;
persistence::HomeIdentity g_bound {};

auto LocalPlayer() noexcept -> Unit* {
	using namespace d2r::rva;
	auto* unit = d2r::Engine<Unit* (*)(uint32_t) noexcept>(ClientPlayer)(d2r::Engine<uint32_t (*)() noexcept>(LocalPlayerSlot)());
	return unit && d2r::At<uint32_t>(unit, UnitType) == 0 && d2r::At<uint8_t*>(unit, UnitData) ? unit : nullptr;
}

auto Complete(Unit* player, const Reward& reward) noexcept -> bool {
	auto* data = d2r::At<uint8_t*>(player, d2r::rva::UnitData) + ChronicleData;
	return d2r::Engine<float (*)(void*, uint8_t) noexcept>(Completion)(data, reward.category) >= 1.0f;
}

// A profile that never ticked the reward has no such setting: off, as D2RCore's restore reads it.
auto ReadSetting(const Reward& reward) noexcept -> int {
	int value = 0;
	return d2r::Engine<bool (*)(const char*, int*) noexcept>(SettingGet)(reward.setting, &value) && value != 0;
}

void Send(const Reward& reward, bool on) noexcept {
#pragma pack(push, 1)
	struct {
		uint8_t command = 0x65;
		uint32_t state, on, variant;
	} packet {0x65, static_cast<uint32_t>(reward.state), on, on && reward.category == Portal.category};
#pragma pack(pop)
	static_assert(sizeof(packet) == 13);
	d2r::Engine<void (*)(void*, int) noexcept>(SendToServer)(&packet, sizeof(packet));
}

void Run(Mirror& m, const Reward& reward, Unit* player, Input in, Cosmetic category) noexcept {
	in.unlocked = Complete(player, reward);
	in.setting = ReadSetting(reward);
	in.stateOn = d2r::Engine<int (*)(Unit*, int) noexcept>(d2r::sig::UnitHasState)(player, reward.state) != 0;
	const auto step = Decide(m, in, GetTickCount64());
	if (step.adopt >= 0 && !EquipCosmetic(category, step.adopt)) m.adoptUntil = 0;  // retried on the next tick
	if (step.setting >= 0) d2r::Engine<bool (*)(const char*, int) noexcept>(SettingSet)(reward.setting, step.setting);
	if (step.send >= 0) Send(reward, step.send != 0);
}

}  // namespace

auto Resolve(uintptr_t exeBase, char* report, size_t size) noexcept -> bool {
	sigscan::Resolve(Own, std::size(Own), exeBase, nullptr, 0);
	for (const auto* e : Own) {
		if (e->state != sigscan::State::Ok) {
			std::snprintf(report, size, "Chronicle rewards off: signature %s %s", e->name, sigscan::StateText(e->state));
			return false;
		}
	}
	g_ready = d2r::sig::UnitHasState.state == sigscan::State::Ok;
	return g_ready;
}

// The host replicates only the marker. Read it on each visible player, including a player already
// wearing it when we join. SDK 0x65 cannot express another reward. Use the existing client missile
// factory for a stationary visual, with no server missile, damage or traffic per step.
void DrawTrails() noexcept {
	using namespace d2r::rva;
	static Trails trails;
	static uint64_t after = 0;
	const auto now = GetTickCount64();
	if (!g_ready || now < after) return;
	after = now + 60;
	auto* local = LocalPlayer();
	// 1.4.0 ClientFindUnit begins movsxd r9,edx / lea rax,[rip+disp32] (loader140_cache.inc).
	// Resolve its player buckets from that verified instruction. The standalone ClientUnits signature
	// has no paired cache entry. Never guess the address if the lookup changes.
	const auto* find = d2r::Engine<const uint8_t*>(d2r::sig::ClientFindUnit);
	constexpr uint8_t lookup[] = {0x4c, 0x63, 0xca, 0x48, 0x8d, 0x05};
	if (!find || std::memcmp(find, lookup, sizeof(lookup))) return;
	int32_t displacement;
	std::memcpy(&displacement, find + sizeof(lookup), sizeof(displacement));
	auto* buckets = reinterpret_cast<Unit* const*>(find + 10 + displacement);
	const auto tables = d2r::Engine<const uint8_t* (*)(uint32_t) noexcept>(d2r::sig::DataTables);
	if (!local || !tables || !d2r::api.clientCreateMissile || !d2r::api.missileCount ||
	    !d2r::api.unitDataFlag) {
		trails = {};
		return;
	}
	const auto bank = d2r::api.unitDataFlag(local);
	const auto* data = tables(bank);
	if (!data) return;
	// Each look needs its own state and missile row, so older tables keep whichever look they carry.
	const auto states = d2r::At<uint64_t>(data, TablesStateCount);
	const bool genesis = states > aura::GenesisState && d2r::ValidMissile(bank, GenesisPrint);
	const bool angelic = states > aura::AngelicState && d2r::ValidMissile(bank, AngelicPrint);
	if (!genesis && !angelic) return;
	const auto has = d2r::Engine<int (*)(Unit*, int) noexcept>(d2r::sig::UnitHasState);
	Trails current;
	for (int i = 0; i < 128; ++i) {
		auto* unit = buckets[i];
		for (int n = 0; unit && n < 16; ++n, unit = d2r::At<Unit*>(unit, UnitListNext)) {
			if (d2r::At<int>(unit, UnitType) != 0 || has(unit, Footsteps.state)) continue;
			const int missile = genesis && has(unit, aura::GenesisState) ? GenesisPrint
			                  : angelic && has(unit, aura::AngelicState) ? AngelicPrint : 0;
			if (!missile) continue;
			d2r::MissileParams print {};
			if (!d2r::UnitXY(unit, &print.x, &print.y) ||
			    !current.Sample(trails, d2r::At<uint32_t>(unit, UnitIdField), d2r::At<int>(unit, UnitMode),
			                    print.x, print.y, now)) continue;
			print.flags = MissileAtXY;
			print.owner = unit;
			print.missile = missile;
			d2r::api.clientCreateMissile(&print, 0);
		}
	}
	trails = current;
}

void Tick() noexcept {
	if (!g_ready) return;
	auto* player = LocalPlayer();
	const auto choices = playtime::LoadedCosmetics();
	if (!player || !choices) return;
	const auto& [identity, c] = *choices;
	if (std::strcmp(identity.account, g_bound.account) != 0 || std::strcmp(identity.key, g_bound.key) != 0) {  // another character: its choice drives the profile
		g_bound = identity;
		g_backlight = g_portal = g_footsteps = {};
	}
	Run(g_backlight, Backlight, player,
	    {.choice = c.aura, .stored = c.auraStored, .native = AuraChoice::Chronicle, .off = AuraChoice::None}, Cosmetic::Aura);
	Run(g_portal, Portal, player,
	    {.choice = c.portal, .stored = c.portal != PortalChoice::Follow, .native = PortalChoice::Chronicle,
	     .off = PortalChoice::Blue, .hostOwned = c.portal == PortalChoice::Angelic || c.portal == PortalChoice::Invader}, Cosmetic::Portal);
	Run(g_footsteps, Footsteps, player,
	    {.choice = c.footsteps, .stored = c.footstepsStored, .native = FootstepsChoice::Chronicle,
	     .off = FootstepsChoice::None}, Cosmetic::Footsteps);
}

auto ClassLetter() noexcept -> char {
	auto* player = g_ready ? LocalPlayer() : nullptr;
	const int cls = player ? d2r::At<int>(player, d2r::rva::UnitClassId) : -1;
	constexpr char Letters[] = "asnpbdiw";  // Amazon, Sorceress, Necromancer, Paladin, Barbarian, Druid, Assassin, Warlock
	return cls >= 0 && cls < 8 ? Letters[cls] : 0;
}

auto ReadProgress() noexcept -> Progress {
	auto* player = g_ready ? LocalPlayer() : nullptr;
	if (!player) return {};
	return {true, d2r::Engine<int (*)(Unit*, int, int) noexcept>(d2r::sig::UnitStat)(player, 12, 0),
	        Complete(player, Backlight), Complete(player, Portal), Complete(player, Footsteps)};
}

}  // namespace pd2::chronicle
