// Split Throw's returning weapons on the client (#4011), with the engine calls replaced by host probes.
#include "../core-rules/missile/return_missiles.cpp"

#include <array>
#include <cstdlib>
#include <vector>

namespace missiles {
auto CltMissileRecord(Unit* missile) noexcept -> const uint8_t* { return d2r::At<const uint8_t*>(missile, 0x200); }
auto MissileInt(const sigscan::Entry& getter, Unit* missile) noexcept -> int32_t {
	return d2r::Engine<int32_t (*)(Unit*) noexcept>(getter)(missile);
}
auto HitSubMissiles(Game*, Unit*, Unit*) noexcept -> int32_t { return 1; }  // sub_missiles.cpp's, not reached here
}  // namespace missiles

namespace {
std::array<uint8_t, 0x300> axeBytes {}, throwerBytes {};
std::array<uint8_t, 0x400> row {};
std::array<uint8_t, 0x100> path {}, data {};
Unit* axe = reinterpret_cast<Unit*>(axeBytes.data());
Unit* thrower = reinterpret_cast<Unit*>(throwerBytes.data());
Unit* owner = thrower;
d2r::MissileParams made {};
int32_t creates = 0, distance = 0, framesLeft = 40, stepCount = 0;

template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto NamedOwner() noexcept -> int32_t { return d2r::At<int32_t>(axe, d2r::rva::UnitOwnerId); }
int32_t askedOwner = 0;  // the owner id a missile names when the rule asks for its owner
auto Owner(Unit* missile) noexcept -> Unit* { askedOwner = d2r::At<int32_t>(missile, d2r::rva::UnitOwnerId); return owner; }
auto Skill(Unit*) noexcept -> int32_t { return 387; }
auto Level(Unit*) noexcept -> int32_t { return 21; }
auto Frames(Unit*) noexcept -> int32_t { return framesLeft; }
auto Distance(Unit*, Unit*) noexcept -> int32_t { return distance; }
void SetFrames(Unit*, int32_t frames) noexcept { framesLeft = frames; }
void SetTarget(uint8_t* at, Unit* target) noexcept { Put(at, d2r::rva::PathTargetUnit, target); }
void Steer(uint8_t*, Unit*, int32_t, int32_t) noexcept {}
void Step(Unit*, float) noexcept { ++stepCount; }
Unit* created = axe;  // what the next create returns
auto Create(d2r::MissileParams* params, int32_t) noexcept -> Unit* { made = *params; ++creates; return created; }
std::vector<Unit*> own;  // the missiles this client made that are still there
auto FindOwn(int32_t id, int32_t type) noexcept -> Unit* {
	for (Unit* unit : own) {
		if (type == 3 && d2r::At<int32_t>(unit, 0x08) == id) {
			return unit;
		}
	}
	return nullptr;
}
auto DataFlag(Unit*) noexcept -> uint8_t { return 1; }
auto Count(uint32_t) noexcept -> int32_t { return 1130; }
}  // namespace

int main() {
	Bind(d2r::sig::ClientMissileOwner, Owner);
	Bind(d2r::sig::MissileSkill, Skill);
	Bind(d2r::sig::MissileLevel, Level);
	Bind(d2r::sig::MissileCltFrames, Frames);
	Bind(d2r::sig::UnitDistance, Distance);
	Bind(d2r::sig::SetMissileFramesLeft, SetFrames);
	Bind(d2r::sig::PathSetTargetUnit, SetTarget);
	Bind(d2r::sig::PathSteer, Steer);
	Bind(d2r::sig::MissileCltDoDefault, Step);
	Bind(d2r::sig::ClientFindOwnUnit, FindOwn);
	d2r::api.clientCreateMissile = Create;
	d2r::api.unitDataFlag = DataFlag;
	d2r::api.missileCount = Count;
	Put(axeBytes.data(), 0x200, row.data());
	Put(axeBytes.data(), d2r::rva::UnitPath, path.data());
	Put(row.data(), d2r::rva::MsCltHitSubMissile1, int16_t {1096});

	Check(CltHitSpawnReturn(axe, nullptr) == 1 && creates == 1, "a hit starts one returning weapon");
	Check(made.missile == 1096 && made.owner == axe && made.origin == axe && made.flags == 0,
	      "it is the row's, and names the weapon that hit, so its model starts there and not in the thrower's hand");
	Check(made.skill == 387 && made.skillLevel == 21, "with the throw's skill and level");
	Put(row.data(), d2r::rva::MsCltHitSubMissile1, int16_t {-1});
	Check(CltHitSpawnReturn(axe, nullptr) == 1 && creates == 1, "a row without one starts nothing");
	Put(row.data(), d2r::rva::MsCltHitSubMissile1, int16_t {1096});
	owner = nullptr;
	Check(CltHitSpawnReturn(axe, nullptr) == 1 && creates == 1, "nor does a weapon whose thrower is not on this client");
	owner = thrower;

	Put(axeBytes.data(), d2r::rva::UnitData, data.data());
	Put(data.data(), 0x14, 41.0f);
	CltDoThrown(axe, 1.0f);
	Check(creates == 1 && stepCount == 1, "a thrown weapon with range left just flies on");
	Put(data.data(), 0x14, 20.0f);
	CltDoThrown(axe, 0.5f);
	Check(creates == 2 && made.missile == 1096 && stepCount == 2, "its last step starts the return");
	Put(data.data(), 0x14, 0.0f);
	CltDoThrown(axe, 0.5f);
	Check(creates == 2 && stepCount == 3, "once");
	stepCount = 0;

	distance = 3;
	CltDoReturn(axe, 1.0f);
	Check(framesLeft == 40 && stepCount == 1, "it flies on while the thrower is out of reach");
	Check(d2r::At<Unit*>(path.data(), d2r::rva::PathTargetUnit) == thrower, "toward the thrower");
	owner = nullptr;
	CltDoReturn(axe, 1.0f);
	Check(d2r::At<Unit*>(path.data(), d2r::rva::PathTargetUnit) == nullptr && framesLeft == 40 && stepCount == 2,
	      "a thrower who left the client is no target any more: the path step would read the freed unit");
	owner = thrower;
	distance = 2;
	CltDoReturn(axe, 1.0f);
	Check(framesLeft == 0 && stepCount == 3, "and ends at the thrower, as on the server");

	// The return's first steps (#4031): it flies to the thrower, and names the weapon until its model exists.
	constexpr int32_t WeaponId = 55, ThrowerId = 7;
	Put(axeBytes.data(), 0x08, int32_t {90});
	Put(throwerBytes.data(), 0x08, ThrowerId);
	const auto start = [&] {
		own = {axe};
		Put(axeBytes.data(), d2r::rva::UnitOwnerType, int32_t {3});
		Put(axeBytes.data(), d2r::rva::UnitOwnerId, WeaponId);
		distance = 9;
		framesLeft = 40;
		owner = thrower;
		CltHitSpawnReturn(axe, nullptr);
	};
	start();
	for (int step = 1; step <= 2; ++step) {
		CltDoReturn(axe, 0.0f);
		Check(askedOwner == ThrowerId && NamedOwner() == WeaponId, "a first step flies to the thrower and leaves the weapon named");
	}
	CltDoReturn(axe, 0.0f);
	Check(askedOwner == ThrowerId && NamedOwner() == ThrowerId, "the third step names the thrower");
	CltDoReturn(axe, 0.0f);
	Check(NamedOwner() == ThrowerId, "for good");

	start();
	owner = nullptr;
	for (int step = 1; step <= 3; ++step) {
		CltDoReturn(axe, 0.0f);
		Check(d2r::At<Unit*>(path.data(), d2r::rva::PathTargetUnit) == nullptr && framesLeft == 40, "a thrower who leaves in the first steps is no target");
	}

	start();
	distance = 2;
	CltDoReturn(axe, 0.0f);
	Check(framesLeft == 0, "a return next to the thrower is caught at its first step");
	Put(axeBytes.data(), d2r::rva::UnitOwnerId, WeaponId);
	distance = 9;
	CltDoReturn(axe, 0.0f);
	Check(askedOwner == WeaponId, "and leaves nothing behind for the next missile with its id");

	// The host's missiles have ids of their own, so one of its returns can have the id of one this client made.
	constexpr int32_t HostThrowerId = 42;
	std::array<uint8_t, 0x300> hostBytes {};
	Unit* host = reinterpret_cast<Unit*>(hostBytes.data());
	Put(hostBytes.data(), 0x08, int32_t {90});
	Put(hostBytes.data(), d2r::rva::UnitPath, path.data());
	Put(hostBytes.data(), d2r::rva::UnitOwnerId, HostThrowerId);
	const auto hostKeepsItsThrower = [&](const char* name) {
		for (int step = 1; step <= 4; ++step) {
			CltDoReturn(host, 0.0f);
			Check(askedOwner == HostThrowerId && d2r::At<int32_t>(host, d2r::rva::UnitOwnerId) == HostThrowerId &&
			      d2r::At<int32_t>(host, d2r::rva::UnitOwnerType) == 0, name);
		}
	};
	start();
	CltDoReturn(axe, 0.0f);
	hostKeepsItsThrower("the host's return keeps its thrower beside one of ours with its id");
	CltDoReturn(axe, 0.0f);
	Check(askedOwner == ThrowerId && NamedOwner() == WeaponId, "and ours keeps its own");
	start();
	CltDoReturn(axe, 0.0f);
	own.clear();
	hostKeepsItsThrower("a return removed before its third step gives its thrower to no later one with its id");

	// Returns removed early do not pile up, and dropping them leaves the ones still in flight alone.
	start();
	CltDoReturn(axe, 0.0f);
	std::array<uint8_t, 0x300> goneBytes {};
	Put(goneBytes.data(), d2r::rva::UnitOwnerType, int32_t {3});
	Put(goneBytes.data(), d2r::rva::UnitOwnerId, WeaponId);
	created = reinterpret_cast<Unit*>(goneBytes.data());
	for (int32_t id = 1000; id < 1600; ++id) {
		Put(goneBytes.data(), 0x08, id);
		CltHitSpawnReturn(axe, nullptr);  // never in `own`: gone before the next one starts
	}
	created = axe;
	CltDoReturn(axe, 0.0f);
	Check(askedOwner == ThrowerId && NamedOwner() == WeaponId, "a return in flight keeps its thrower while 600 others come and go");
	Check(g_throwers.size() == 2, "only it and the newest are still remembered");
	return 0;
}
