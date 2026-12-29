// Split Throw's return missiles (shit 65, sdo 46, cdo 78).
// Moved verbatim from missile_functions.cpp (#2198).
#include "shared.h"

#include <map>

namespace missiles {

std::atomic<uint32_t> g_returnSpawns {0};
std::atomic<uint32_t> g_returnsCaught {0};


}  // namespace missiles

namespace {



constexpr int32_t ReturnSteerFrames = 2;  // re-aim every 2nd frame; Guided Arrow steers on its own param interval
constexpr int32_t ReturnCatchDistance = 2;  // subtiles from the thrower that count as caught
constexpr int MissileRangeLeft = 0x14;  // float in the missile's data, RangePerFrame a frame (SetMissileFramesLeft writes it)
constexpr float RangePerFrame = 40.0f;

// Point the missile's path at `owner` and re-aim it every ReturnSteerFrames frames. Shared by both halves.
void SteerHome(Unit* missile, Unit* owner, int32_t framesLeft) noexcept {
	using namespace d2r::rva;
	uint8_t* path = At<uint8_t*>(missile, UnitPath);
	if (path == nullptr) {
		return;
	}
	if (At<Unit*>(path, PathTargetUnit) != owner) {
		d2r::Engine<void (*)(uint8_t*, Unit*) noexcept>(d2r::sig::PathSetTargetUnit)(path, owner);
	}
	if (framesLeft % ReturnSteerFrames == 0) {
		d2r::Engine<void (*)(uint8_t*, Unit*, int32_t, int32_t) noexcept>(d2r::sig::PathSteer)(path, missile, 0, 1);
	}
}

}  // namespace

// shit 65: on a collision, start HitSubMissile1-4 (the <name>return row) at the missile, as D2R's srvhit 4 does.
// shortcut: approximation from PD2's data, srvhit 4 runs on any collision (ground and walls too) and explodes the
// sub-missile when the parent row has an explosion; PD2's may differ. Upgrade when PD2's shit 65 is read from
// ProjectDiablo.dll. Returns srvhit 4's result, so the collision deals the missile's damage as srvhit 4's do.
auto SrvHitSpawnReturn(Game* game, Unit* missile, Unit* hit) noexcept -> int32_t {
	const int32_t result = HitSubMissiles(game, missile, hit);
	if (result != 1) {  // 1: no missile row, or the thrower left the game
		++g_returnSpawns;
	}
	return result;
}

// sdo 46 (PD2 sdo 38): fly back to the thrower and end on reaching them; otherwise the default missile frame.
// shortcut: approximation from PD2's data (Guided Arrow's steering, aimed at the owner); homing, PD2's catch distance
// and steering rate are guesses. Upgrade when PD2's sdo 38 is read from ProjectDiablo.dll.
auto SrvDoReturn(Game* game, Unit* missile) noexcept -> int64_t {
	using namespace d2r::rva;
	const auto fallback = d2r::Engine<MissileSrvDoFn>(d2r::sig::MissileSrvDoDefault);
	Unit* owner = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner)(game, missile);
	if (owner == nullptr) {
		return fallback(game, missile);
	}
	if (d2r::Engine<int32_t (*)(Unit*, Unit*) noexcept>(d2r::sig::UnitDistance)(missile, owner) <= ReturnCatchDistance) {
		++g_returnsCaught;
		return d2r::Engine<int64_t (*)(Game*, Unit*, Unit*, int32_t) noexcept>(d2r::sig::MissileSrvEnd)(game, missile, nullptr, 1);
	}
	SteerHome(missile, owner, d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::MissileSrvFrames)(missile));
	return fallback(game, missile);
}

// A client builds a missile's model at the hand of the unit the missile names as its owner (0x750fb0 ->
// 0x771a10), so a return that names the thrower appears in the thrower's hand and slides out to its place. The return names
// the thrown weapon until its model exists; these are the throwers, by return missile id (#4031). An entry holds only for a
// missile that still names that weapon: the host's missiles have ids of their own, so one of its returns can have the same.
struct Thrower {
	int32_t type;
	int32_t id;
	int32_t weaponType;
	int32_t weaponId;
	int32_t steps;
};
constexpr int32_t ModelSteps = 3;  // client steps before the return names its thrower
std::map<int32_t, Thrower> g_throwers;  // the client's missiles step on one thread

void NameOwner(Unit* missile, int32_t type, int32_t id) noexcept {
	*reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(missile) + d2r::rva::UnitOwnerType) = type;
	*reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(missile) + d2r::rva::UnitOwnerId) = id;
}

auto NamesWeapon(Unit* missile, const Thrower& thrower) noexcept -> bool {
	return At<int32_t>(missile, d2r::rva::UnitOwnerType) == thrower.weaponType && At<int32_t>(missile, d2r::rva::UnitOwnerId) == thrower.weaponId;
}

// A return can leave the client before its last model step (its room goes, the game ends): forget those, keep the ones in flight.
void DropGoneReturns() noexcept {
	const auto find = d2r::Engine<Unit* (*)(int32_t, int32_t) noexcept>(d2r::sig::ClientFindOwnUnit);
	std::erase_if(g_throwers, [find](const auto& entry) {
		Unit* missile = find(entry.first, 3);
		return missile == nullptr || !NamesWeapon(missile, entry.second);
	});
}

// chit 73 (ours, #4011): where a client's copy of the thrown weapon hits, it starts CltHitSubMissile1, the row shit 65
// starts on the server. The create call tells no client about that one: D2R sends a missile only to clients that begin to
// watch its room, never to the owner's. PD2's rows name no client hit function.
auto CltHitSpawnReturn(Unit* missile, Unit* /*hit*/) noexcept -> int32_t {
	const uint8_t* row = missile != nullptr ? CltMissileRecord(missile) : nullptr;
	Unit* owner = row != nullptr ? d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::ClientMissileOwner)(missile) : nullptr;
	if (owner == nullptr) {
		return 1;
	}
	d2r::MissileParams params;
	std::memset(&params, 0, sizeof(params));
	params.owner = missile;
	params.origin = missile;
	params.missile = At<int16_t>(row, d2r::rva::MsCltHitSubMissile1);
	params.skill = MissileInt(d2r::sig::MissileSkill, missile);
	params.skillLevel = MissileInt(d2r::sig::MissileLevel, missile);
	if (d2r::ValidMissile(d2r::api.unitDataFlag(missile), params.missile)) {
		if (Unit* made = d2r::api.clientCreateMissile(&params, 0); made != nullptr) {
			DropGoneReturns();
			g_throwers[At<int32_t>(made, 0x08)] = {At<int32_t>(owner, 0x00), At<int32_t>(owner, 0x08),
			                                       At<int32_t>(made, d2r::rva::UnitOwnerType), At<int32_t>(made, d2r::rva::UnitOwnerId), 0};
		}
	}
	return 1;
}

// cdo 82 (ours, #4011): the client's copy of the thrown weapon, D2R's own step. A weapon that hits nothing flies back from the
// end of its range too: the server runs the hit function there (0x4631eb), the client only with AlwaysExplode (0x1b5742).
// So the step that uses up the range starts the return first. It takes 40 a frame off the range left (0x3be6c0).
void CltDoThrown(Unit* missile, float partFrame) noexcept {
	const uint8_t* data = At<uint8_t*>(missile, d2r::rva::UnitData);
	const float left = data != nullptr ? At<float>(data, MissileRangeLeft) : 0.0f;
	if (left > 0.0f && left <= partFrame * RangePerFrame) {
		CltHitSpawnReturn(missile, nullptr);
	}
	d2r::Engine<MissileCltDoFn>(d2r::sig::MissileCltDoDefault)(missile, partFrame);
}

// cdo 78 (PD2 cdo 70): the client's copy steers the same way and ends at the thrower too: the server's end reaches no client.
// A thrower who left this client is a freed unit, and the path step (0x3812d0) reads the path's target: drop it, as Guided
// Arrow's client step does (0xfbd10). The server's step does it for every missile (0x491b50).
void CltDoReturn(Unit* missile, float partFrame) noexcept {
	using namespace d2r::rva;
	const int32_t sourceType = At<int32_t>(missile, UnitOwnerType);
	const int32_t sourceId = At<int32_t>(missile, UnitOwnerId);
	const auto thrower = g_throwers.find(At<int32_t>(missile, 0x08));
	const bool pending = thrower != g_throwers.end() && NamesWeapon(missile, thrower->second);
	bool caught = false;
	if (pending) {
		NameOwner(missile, thrower->second.type, thrower->second.id);
	}
	Unit* owner = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::ClientMissileOwner)(missile);
	if (owner == nullptr) {
		uint8_t* path = At<uint8_t*>(missile, UnitPath);
		if (path != nullptr && At<Unit*>(path, PathTargetUnit) != nullptr) {
			d2r::Engine<void (*)(uint8_t*, Unit*) noexcept>(d2r::sig::PathSetTargetUnit)(path, nullptr);
		}
	} else if (d2r::Engine<int32_t (*)(Unit*, Unit*) noexcept>(d2r::sig::UnitDistance)(missile, owner) <= ReturnCatchDistance) {
		d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetMissileFramesLeft)(missile, 0);  // the step below ends it
		caught = true;
	} else {
		SteerHome(missile, owner, d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::MissileCltFrames)(missile));
	}
	if (pending) {
		if (caught || ++thrower->second.steps >= ModelSteps) {
			g_throwers.erase(thrower);
		} else {
			NameOwner(missile, sourceType, sourceId);
		}
	}
	d2r::Engine<MissileCltDoFn>(d2r::sig::MissileCltDoDefault)(missile, partFrame);
}
