// Blade Fury's fragment (W32) and Blessed Hammer (W20).
// Moved verbatim from missile_functions.cpp (#2198).
#include "shared.h"

#include "../skill/registry.h"
#include "kick_base.h"  // CallTarget
#include "off_switch.h"
#include "room_send.h"

namespace missiles {

std::atomic<uint32_t> g_fragmentWalls {0};
std::atomic<uint32_t> g_fragmentSplits {0};
std::atomic<uint32_t> g_fragmentDamage {0};
std::atomic<uint32_t> g_fragmentClientWalls {0};
std::atomic<uint32_t> g_fragmentSends {0};
std::atomic<uint32_t> g_hammerFrames {0};
std::atomic<uint32_t> g_hammerHits {0};
std::atomic<uint32_t> g_hammerKept {0};
std::atomic<uint32_t> g_hammerClientFrames {0};

auto MissileInt(const sigscan::Entry& getter, Unit* missile) noexcept -> int32_t {
	return d2r::Engine<int32_t (*)(Unit*) noexcept>(getter)(missile);
}

}  // namespace missiles

// --- Blade Fury's fragment (PD2 shit 34 -> 69, chit 6 -> 68, dmg 19; W32, docs/research/skills/w32-blade-fury.md) ----------
namespace {


constexpr uint32_t FragmentFlags = 0x22;  // from the origin (the fragment), aimed at an offset: PD2's flags
constexpr uint16_t ResultFlag20 = 0x20;   // PD2's dmg 19 sets this result bit; the same bit in D2R's block
constexpr double DirectionsPerRadian = 64.0 / (2.0 * 3.14159265358979323846);  // PD2's 0x1044fbd0

// D2's 64 directions wrap. PD2 takes a signed % 64, so a negative index reads before its direction tables
// (docs/pd2/origin-bugs.md).
constexpr auto Direction64(int32_t d) noexcept -> int32_t {
	return ((d % 64) + 64) % 64;
}
static_assert(Direction64(-5) == 59 && Direction64(64) == 0 && Direction64(3) == 3);

// A new fragment's frames: the parent's less sHitPar3, at least cHitPar1 on a first wall bounce, 0 under cHitPar2.
constexpr auto ChildFrames(int32_t left, int32_t drop, int32_t firstMin, int32_t floor) noexcept -> int32_t {
	const int32_t frames = std::max(std::max(left - drop, 0), firstMin);
	return frames < floor ? 0 : frames;
}
static_assert(ChildFrames(20, 2, 10, 5) == 18 && ChildFrames(6, 2, 10, 5) == 10 && ChildFrames(6, 2, 0, 5) == 0);


auto AtLeast1(int32_t v) noexcept -> int32_t {
	return v == 0 ? 1 : v;  // PD2 reads an empty sHitPar1-3 as 1
}

// 1.13c's #10573 at sizes 0-2 (D2Common 0x4c570 / 0x4c5c0): the subtile, plus its four neighbours from size 2 on.
// shortcut: size 3 and up test the plus too, where 1.13c tests a wider box; fragments are size 1 (tested at 1 and 2).
// Upgrade when a missile of size 3 or more reaches it.
auto Collides(void* room, int32_t x, int32_t y, int32_t size) noexcept -> bool {
	const auto at = d2r::Engine<uint64_t (*)(void*, int32_t, int32_t, uint16_t) noexcept>(d2r::sig::CollisionAt);
	const uint16_t mask = d2r::rva::CollisionMissile;
	if (at(room, x, y, mask) != 0) {
		return true;
	}
	return size >= 2 &&
	       (at(room, x - 1, y, mask) | at(room, x + 1, y, mask) | at(room, x, y - 1, mask) | at(room, x, y + 1, mask)) != 0;
}

// PD2's wall bounce, both halves (server 0x103a7c70, client 0x103a6530): the owner -> fragment direction mirrored
// across x, else across y, gives sHitPar1 fragments sHitPar2 directions apart; each takes the first mirror whose point
// `size` subtiles ahead is free. Children get generation + 1 and ChildFrames; the parent ends. -1 when PD2 does not
// bounce (frames outside its window, the fragment not in a wall, no owner position).
template <typename Create>
auto WallBounce(Unit* missile, Unit* owner, const uint8_t* row, int32_t generation, Create create) noexcept -> int32_t {
	using namespace d2r::rva;
	const int32_t left = MissileInt(d2r::sig::MissileSrvFrames, missile);
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(missile);
	int32_t x = 0, y = 0, ox = 0, oy = 0;
	if (left > MissileInt(d2r::sig::MissileActivateFrame, missile) || left < 2 || MissileInt(d2r::sig::MissileCltFrames, missile) <= 0 ||
	    room == nullptr || !d2r::UnitXY(missile, &x, &y) || !d2r::UnitXY(owner, &ox, &oy)) {
		return -1;
	}
	const int32_t size = MissileInt(d2r::sig::UnitSize, missile);
	const double dx = x - ox, dy = y - oy, length = std::sqrt(dx * dx + dy * dy);
	if (!Collides(room, x, y, size + 1) || length == 0.0) {  // PD2 divides by the length unchecked
		return -1;
	}
	const int32_t count = AtLeast1(At<int32_t>(row, MsHitPar1)), step = AtLeast1(At<int32_t>(row, MsHitPar2));
	const int32_t frames = ChildFrames(left, AtLeast1(At<int32_t>(row, MsHitPar3)),
	                                   generation == 0 ? At<int32_t>(row, MsCltHitPar1) : 0, At<int32_t>(row, MsCltHitPar2));
	const auto* tx = reinterpret_cast<const int32_t*>(d2r::sig::DirectionX.address);
	const auto* ty = reinterpret_cast<const int32_t*>(d2r::sig::DirectionY.address);
	int32_t created = 0;
	for (int32_t i = 0, offset = -((count - 1) / 2) * step; i < count; ++i, offset += step) {
		for (int axis = 0; axis < 2; ++axis) {
			const double rx = axis == 0 ? -dx : dx, ry = axis == 0 ? dy : -dy;
			double angle = std::atan2(ry, rx) * DirectionsPerRadian;
			angle += angle < 0.0 ? 64.0 : 0.0;
			const int32_t d = Direction64(static_cast<int32_t>(angle) + offset);
			const double reach = size / std::sqrt(static_cast<double>(tx[d] * tx[d] + ty[d] * ty[d]));
			if (Collides(room, static_cast<int32_t>(tx[d] * reach + x), static_cast<int32_t>(ty[d] * reach + y), size)) {
				continue;
			}
			if (Unit* child = create(tx[d], ty[d])) {
				d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetMissileBounces)(child, generation + 1);
				d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetMissileFramesLeft)(child, frames);
				++created;
			}
			break;
		}
	}
	d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetMissileFramesLeft)(missile, 0);
	return created;
}

auto FragmentParams(Unit* owner, Unit* missile, int32_t sub) noexcept -> d2r::MissileParams {
	d2r::MissileParams params;
	std::memset(&params, 0, sizeof(params));
	params.flags = FragmentFlags;
	params.owner = owner;
	params.origin = missile;
	params.missile = sub;
	params.skill = MissileInt(d2r::sig::MissileSkill, missile);
	params.skillLevel = MissileInt(d2r::sig::MissileLevel, missile);
	// The parent's cast, as D2R's srvhit 4 and 12 pass it on. Left 0 the create takes the owner's newest cast, and Next
	// Hit Delay (kept per cast and target) let a split blade hit the unit its parent just hit (#4020).
	params.sourceKey = MissileInt(d2r::sig::UnitStateKey, missile);
	return params;
}

}  // namespace

// --- Blessed Hammer (W20, docs/research/skills/w20-blessed-hammer.md) ------------------------------------------------------
namespace {


constexpr uint32_t HammerCollisionMask = 0x180;  // players and monsters only: no wall stops the hammer

// Both halves set the path's mask before the default frame, as PD2 does every frame; null without missile data or
// a path (PD2 then skips the frame).
auto HammerPath(Unit* missile) noexcept -> uint8_t* {
	if (missile == nullptr || At<uint8_t*>(missile, d2r::rva::UnitData) == nullptr) {
		return nullptr;
	}
	uint8_t* path = At<uint8_t*>(missile, d2r::rva::UnitPath);
	if (path != nullptr) {
		d2r::Engine<void (*)(uint8_t*, uint32_t) noexcept>(d2r::sig::PathSetCollisionMask)(path, HammerCollisionMask);
	}
	return path;
}

auto LastHitId(Unit* missile) noexcept -> uint32_t {
	const uint8_t* data = At<uint8_t*>(missile, d2r::rva::UnitData);
	return data != nullptr ? At<uint32_t>(data, d2r::rva::MdLastHitId) : 0xffffffffu;
}

}  // namespace

namespace {

// D2R 93847 0x537bc0 (client, game, missile, 1): builds and sends the missile packet 0x73 to one client, as PD2's
// 0x1037fe90 (1.13c D2Game 0x7b0a0) does per player. Resolved from its call in the unit assign 0x538690 (at 0x538817),
// which skips the owner's client, and the room change sync 0x48f4f0 sends a unit only to a room's new watchers: a
// fragment the server makes at the hit reaches no client by itself. The debug missile command sends with 1 right after
// its create, as here. Null when the call is not found or core-rules-off.txt names "fragmentsend".
constexpr const char* SendMissileCall = "49 8b cf e8 ?? ?? ?? ?? 44 8b c8 4c 8b c6 48 8b d7 49 8b ce e8";
constexpr uint32_t SendMissileAt = 20;
using SendMissileFn = void (*)(void* client, Game* game, Unit* missile, int32_t flag) noexcept;
SendMissileFn g_sendMissile = nullptr;

}  // namespace

// Sends a missile the server made at a hit once to each client watching its room (a client that sees it later gets it
// from D2R's own room change sync; a repeat assign of the same id replaces the client's unit). No retries.
// shortcut: the packet has no generation, so a client's copy of a split fragment is generation 0 and its wall bounces
// draw with PD2's first-bounce frames; the server's hits and damage are unchanged. Upgrade if a check shows extra drawn
// bounces.
auto missiles::SendToWatchers(Game* game, Unit* missile) noexcept -> uint32_t {
	const SendMissileFn send = g_sendMissile;
	if (send == nullptr) {
		return 0;
	}
	const auto* room = static_cast<const uint8_t*>(d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(missile));
	return static_cast<uint32_t>(pd2::room_send::ToWatchers(room, [&](void* client) { send(client, game, missile, 1); }));
}

// Only bladefragment1 uses sdo 48. PD2 0x103a9270/0x103a9350 shares this row's delay across a player's throws.
// The SDK has no pre-collision delay filter. Reuse the player's first blade cast ID in this game instead of inventing
// an ID that could alias another skill. As for Infernal Descent, the counter key is a tag and the 24-bit unit ID.
// Stock sdo 1 still checks each target and expires the delay. Never change the player's current cast.
auto SrvDoBladeFragment(Game* game, Unit* missile) noexcept -> int64_t {
	if (game == nullptr || missile == nullptr) {
		return 0;
	}
	Unit* owner = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner)(game, missile);
	if (owner != nullptr && At<int32_t>(owner, d2r::rva::UnitType) == 0) {
		uint32_t key = 0x4b000000u | (At<uint32_t>(owner, d2r::rva::UnitIdField) & 0xffffffu);
		auto* first = d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
		    reinterpret_cast<uint8_t*>(game) + d2r::rva::GameCounters, &key);
		const int32_t cast = MissileInt(d2r::sig::UnitStateKey, missile);
		if (first != nullptr && *first == 0) {
			*first = cast;
		} else if (first != nullptr && cast != *first) {
			d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetUnitStateKey)(missile, *first);
		}
	}
	return d2r::Engine<MissileSrvDoFn>(d2r::sig::MissileSrvDoDefault)(game, missile);
}
PD2R_SLOT(73, MissileSrvDo, 48, static_cast<MissileSrvDoFn>(SrvDoBladeFragment), "blade delay")

// shit 69 (PD2 34, 0x103a7c70; bladefragment1): a fragment of generation cHitPar3 or more only deals its damage (3).
// Otherwise a wall hit bounces it (WallBounce, HitSubMissile1) and returns 0; a unit hit splits it with Param1% chance
// into sHitPar1 - 1 fragments sHitPar2 directions apart from a random one, with the parent's frames less sHitPar3 (0
// under cHitPar2), and returns 3.
// Each split fragment then goes to every in-game client watching its room, the shooter's too (SendToWatchers, #2139).
// shortcut: the roll is the owner's seed, where PD2 calls the C runtime's rand(); the odds are the same. Upgrade only if
// a check needs PD2's exact sequence.
auto SrvHitBladeFragment(Game* game, Unit* missile, Unit* hit) noexcept -> int32_t {
	using namespace d2r::rva;
	if (game == nullptr || missile == nullptr) {
		return 0;
	}
	const uint32_t dataFlag = d2r::DataFlag(game);
	const auto* row = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::MissileRecord)(
		dataFlag, At<int32_t>(missile, UnitClassId));
	Unit* owner = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner)(game, missile);
	if (row == nullptr || owner == nullptr) {
		return 0;
	}
	const int32_t generation = MissileInt(d2r::sig::MissileBounces, missile);
	d2r::MissileParams params = FragmentParams(owner, missile, At<int16_t>(row, MsHitSubMissile1));
	if (generation >= At<int32_t>(row, MsCltHitPar3)) {
		return 3;
	}
	if (!d2r::ValidMissile(dataFlag, params.missile)) {
		return hit == nullptr ? 0 : 3;
	}
	const auto create = [&](int32_t dx, int32_t dy) {
		params.targetX = dx;
		params.targetY = dy;
		return d2r::api.createMissile(game, &params);
	};
	if (hit == nullptr) {
		const int32_t created = WallBounce(missile, owner, row, generation, create);
		if (created >= 0) {
			++g_fragmentWalls;
		}
		return 0;
	}
	uint32_t roll = d2r::RandomBelow(d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::UnitSeed)(owner), 0x8000);
	const int32_t chance = std::clamp(At<int32_t>(row, MsParam1), 0, 100);
	const int32_t count = AtLeast1(At<int32_t>(row, MsHitPar1)) - 1, step = AtLeast1(At<int32_t>(row, MsHitPar2));
	const int32_t frames = ChildFrames(MissileInt(d2r::sig::MissileSrvFrames, missile), AtLeast1(At<int32_t>(row, MsHitPar3)), 0,
	                                   At<int32_t>(row, MsCltHitPar2));
	const bool split = static_cast<int32_t>(roll % 100) < chance && count > 0;
	const auto* tx = reinterpret_cast<const int32_t*>(d2r::sig::DirectionX.address);
	const auto* ty = reinterpret_cast<const int32_t*>(d2r::sig::DirectionY.address);
	int32_t created = 0;
	for (int32_t i = 0, offset = -((count - 1) / 2) * step; split && i < count; ++i, offset += step, roll += 0x11) {
		const int32_t d = Direction64(static_cast<int32_t>(roll & 63) + offset);
		if (Unit* child = create(tx[d], ty[d])) {
			d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetMissileBounces)(child, generation + 1);
			d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetMissileFramesLeft)(child, frames);
			g_fragmentSends += SendToWatchers(game, child);
			++created;
		}
	}
	++g_fragmentSplits;
	return 3;
}

// dmg 19 (PD2 0x103a7130): the hit keeps dParam2% of its life, mana and stamina leech (PD2's unsigned multiply and
// divide); a roll over dParam1 (of 0-99) sets result flag 0x20, and on a fragment of a later generation drops the
// leech.
// shortcut: the roll is the fragment's seed, where PD2 calls the C runtime's rand(); the odds are the same. Upgrade
// only if a check needs PD2's exact sequence.
void SrvDmgBladeFragment(Game* game, Unit* missile, Unit* target, d2r::Damage* damageBlock) noexcept {
	auto* damage = reinterpret_cast<uint8_t*>(damageBlock);  // the block is opaque in the toolkit; its fields are read by offset
	using namespace d2r::rva;
	if (game == nullptr || missile == nullptr || target == nullptr || damage == nullptr) {
		return;
	}
	const auto* row = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::MissileRecord)(
		d2r::DataFlag(game), At<int32_t>(missile, UnitClassId));
	if (row == nullptr) {
		return;
	}
	const auto keep = static_cast<uint32_t>(At<int32_t>(row, MsDParam2));
	for (int field : {DamageLifeLeech, DamageManaLeech, DamageStaminaLeech}) {
		auto* value = reinterpret_cast<uint32_t*>(damage + field);
		*value = *value * keep / 100;
	}
	const auto roll = static_cast<int32_t>(d2r::RandomBelow(d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::UnitSeed)(missile), 100));
	const int32_t generation = MissileInt(d2r::sig::MissileBounces, missile);
	const bool flagged = At<int32_t>(row, MsDParam1) < roll;
	if (flagged) {
		*reinterpret_cast<uint16_t*>(damage + DamageResult) |= ResultFlag20;
		if (generation != 0) {
			for (int field : {DamageLifeLeech, DamageManaLeech, DamageStaminaLeech}) {
				*reinterpret_cast<uint32_t*>(damage + field) = 0;
			}
		}
	}
	++g_fragmentDamage;
}

// chit 68 (PD2 6, 0x103a6530): the client's copy of the wall bounce with CltHitSubMissile1, so each client draws the
// fragments it predicts; a unit hit draws nothing more.
auto CltHitBladeFragment(Unit* missile, Unit* hit) noexcept -> int32_t {
	using namespace d2r::rva;
	const uint8_t* row = missile != nullptr && hit == nullptr ? CltMissileRecord(missile) : nullptr;
	if (row == nullptr) {
		return 1;
	}
	const int32_t generation = MissileInt(d2r::sig::MissileBounces, missile);
	Unit* owner = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::ClientMissileOwner)(missile);
	d2r::MissileParams params = FragmentParams(owner, missile, At<int16_t>(row, MsCltHitSubMissile1));
	if (generation >= At<int32_t>(row, MsCltHitPar3) || owner == nullptr ||
	    !d2r::ValidMissile(d2r::api.unitDataFlag(missile), params.missile)) {
		return 1;
	}
	const int32_t created = WallBounce(missile, owner, row, generation, [&](int32_t dx, int32_t dy) {
		params.targetX = dx;
		params.targetY = dy;
		return d2r::api.clientCreateMissile(&params, 0);
	});
	if (created >= 0) {
		++g_fragmentClientWalls;
	}
	return 1;
}

// sdo 47 (PD2 40, ProjectDiablo.dll 0x103a7410): srvdo 1 with the path colliding only with units; a frame that ends
// on a collision (2) with range frames left goes on (1).
auto SrvDoBlessedHammer(Game* game, Unit* missile) noexcept -> int64_t {
	using namespace d2r::rva;
	uint8_t* path = game != nullptr ? HammerPath(missile) : nullptr;
	if (path == nullptr) {
		return 0;
	}
	const uint32_t hitBefore = LastHitId(missile);
	int64_t result = d2r::Engine<MissileSrvDoFn>(d2r::sig::MissileSrvDoDefault)(game, missile);
	// shortcut: reads the missile after srvdo 1, which ends a missile by its mode (the unit is freed later in the
	// frame, as in 1.13c); move the reads before the call if a hammer end ever crashes here
	const int32_t framesLeft = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::MissileSrvFrames)(missile);
	if (result == 2 && framesLeft > 0) {
		result = 1;
		++g_hammerKept;
	}
	const uint32_t hitAfter = LastHitId(missile);
	if (hitAfter != hitBefore && hitAfter != 0xffffffffu) {
		++g_hammerHits;
	}
	++g_hammerFrames;
	return result;
}

// cdo 80 (PD2 72, ProjectDiablo.dll 0x103a6300): the client's copy flies the same path: cltdo 1 with the same mask.
void CltDoBlessedHammer(Unit* missile, float partFrame) noexcept {
	uint8_t* path = HammerPath(missile);
	if (path == nullptr) {
		return;
	}
	d2r::Engine<MissileCltDoFn>(d2r::sig::MissileCltDoDefault)(missile, partFrame);
	++g_hammerClientFrames;
}

auto InstallFragmentSend(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const bool off = off_switch::Off("fragmentsend");
	const uint64_t send = off ? 0 : kick_base::CallTarget(context->exeBase, SendMissileCall, SendMissileAt);
	g_sendMissile = reinterpret_cast<SendMissileFn>(send);
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; blade fragment send%s", off ? " off" : send != 0 ? "" : " FAILED");
	}
	return off || send != 0;
}

PD2R_RULE(InstallFragmentSend, 600)
