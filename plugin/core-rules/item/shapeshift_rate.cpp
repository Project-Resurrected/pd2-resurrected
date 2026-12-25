// Werewolf and Werebear attack speed (#3615): PD2's (1.13c's) weapon-first formula in D2R's unit rate setter 0x350b40, which
// runs on the server and on every client. The formula is in common/shapeshift_rate.h.
//
// 1.13c D2Common +0x33110 clamps a player's rate to 15..175 and, in a meleeonly state (+0x33c20), multiplies it with +0x50ce0:
// the unit's current frame count (+0x48) over the frames its human attack takes with the weapon (+0x267f0). The mode setter
// calls it (+0x336c7) before it writes the new mode's frame count (+0x336d7), so the count is the neutral animation's.
// D2R (block 0x3514c3..0x351597, same condition) caps at 250 and spreads all IAS alike over the human attack's frames.
//
// Three byte patches, all or none; no SDK service covers a unit's animation rate:
// - the block's form animation is looked up in neutral (mode 1) instead of attack (mode 4);
// - its arithmetic calls ShapeshiftRate (rsi unit, rdi neutral row, rax human attack row, r15d the rate) into edi. D2R's cap is
//   left alone: 15..175 of a value cut to 15..250 is the same;
// - the dual wield block's class test loses D2R's extra `restrict` state test (0x3484e0 -> 0x348510), which 1.13c lacks: a
//   shapeshifted Barbarian's or Assassin's two weapons count as in human form (patches.cpp, #1867, patches other bytes there).
// The neutral count is always used. 1.13c would take the attack's own count when something refreshes the rate mid-swing.
#include "shared.h"
#include "shapeshift_rate.h"

namespace {

constexpr int UnitAnimData = 0x70;                       // the current mode's animdata row
constexpr int AnimDataFrames = 0x8, AnimDataSpeed = 0xc;  // int32 each
constexpr int InventoryMainWeapon = 0x38;                // uint32 unit id of the main weapon (D2R's getter 0x387690)
constexpr int32_t ItemTypeWeapon = 45, ArmRight = 4, ArmLeft = 5, ItemAttackRate = 68, ItemFasterAttack = 93;

// 1.13c +0x31b90 for a skill of weapsel 0, all a form can use: the main weapon of two, else the one worn. D2R's getter takes
// the right arm's in a form.
auto FormWeapon(Unit* unit) noexcept -> Unit* {
	Unit* worn = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::ClientUnitWeapon)(unit);
	void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(unit, __FILE__, __LINE__);
	if (worn == nullptr || inventory == nullptr) {
		return worn;
	}
	for (const int32_t arm : {ArmLeft, ArmRight}) {
		Unit* item = d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::InventoryBodyItem)(inventory, arm);
		if (item != nullptr && At<uint32_t>(item, d2r::rva::UnitIdField) == At<uint32_t>(inventory, InventoryMainWeapon) &&
		    d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType)(item, ItemTypeWeapon) != 0) {
			return item;
		}
	}
	return worn;
}

auto ShapeshiftRate(Unit* unit, const uint8_t* neutral, const uint8_t* attack, int32_t rate) noexcept -> int32_t {
	using namespace pd2::shapeshift;
	int32_t frames = NoWeaponFrames;
	if (Unit* weapon = FormWeapon(unit); weapon != nullptr) {
		const auto stat = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat);
		frames = WeaponFrames(At<int32_t>(attack, AnimDataFrames), At<int32_t>(attack, AnimDataSpeed),
		                      stat(weapon, ItemAttackRate, 0) + stat(weapon, ItemFasterAttack, 0));
	}
	return AttackRate(At<int32_t>(neutral, AnimDataFrames), frames, At<int32_t>(At<const uint8_t*>(unit, UnitAnimData), AnimDataSpeed),
	                  rate);
}

constexpr uint8_t ModeAttack[] = {0x41, 0xb8, 0x04, 0x00, 0x00, 0x00};   // mov r8d,4
constexpr uint8_t ModeNeutral[] = {0x41, 0xb8, 0x01, 0x00, 0x00, 0x00};  // mov r8d,1 (NU for a player and a monster)
constexpr uint32_t ArithmeticAt = 0x52;                                  // from that mov to the block's arithmetic ...
constexpr uint32_t BlockEndAt = 0xb8;                                    // ... and to the block's end
constexpr uint8_t ArithmeticStock[] = {0x44, 0x8b, 0x57, 0x08, 0x44, 0x0f, 0xaf, 0x78, 0x0c, 0x44, 0x8b, 0x40, 0x08, 0xb8, 0x1f,
                                       0x85, 0xeb, 0x51, 0x41, 0xf7, 0xe7, 0x41, 0x8b, 0xc2, 0x41, 0xc1, 0xe2, 0x08};

// The gate still calls D2R's own test (0x3484e0), whose call at +9 is DualWieldClass: nothing else redirected it first
auto GateIsStock() noexcept -> bool {
	const auto target = [](uint64_t call) noexcept -> uint64_t {
		const auto* bytes = reinterpret_cast<const uint8_t*>(call);
		return bytes[0] == 0xe8 ? call + 5 + At<int32_t>(bytes, 1) : 0;
	};
	const uint64_t test = target(d2r::sig::DualWieldClassCall.address);
	return test != 0 && target(test + 9) == d2r::sig::DualWieldClass.address;
}

auto PatchShapeshiftRate(const D2RL::PluginContext* context) noexcept -> bool {
	const uint64_t mode = d2r::sig::ShapeshiftFormMode.rva;
	const uint64_t gate = d2r::sig::DualWieldClassCall.rva;
	// mov rcx,rsi / mov rdx,rdi / mov r8,rax / mov r9d,r15d / mov rax,ShapeshiftRate / call rax / mov edi,eax / jmp the block's
	// end. The setter's own frame is 16-aligned here and has the shadow space for its calls.
	uint8_t call[sizeof(ArithmeticStock)] = {0x48, 0x8b, 0xce, 0x48, 0x8b, 0xd7, 0x4c, 0x8b, 0xc0, 0x45, 0x8b, 0xcf, 0x48, 0xb8,
	                                         0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xd0, 0x8b, 0xf8, 0xeb,
	                                         static_cast<uint8_t>(BlockEndAt - ArithmeticAt - sizeof(ArithmeticStock))};
	const uint64_t target = reinterpret_cast<uint64_t>(&ShapeshiftRate);
	std::memcpy(call + 14, &target, sizeof(target));
	uint8_t gateStock[5];
	std::memcpy(gateStock, reinterpret_cast<const void*>(d2r::sig::DualWieldClassCall.address), sizeof(gateStock));
	uint8_t gateCall[5] = {0xe8};
	const int32_t rel = static_cast<int32_t>(static_cast<int64_t>(d2r::sig::DualWieldClass.rva) - static_cast<int64_t>(gate + 5));
	std::memcpy(gateCall + 1, &rel, sizeof(rel));
	const auto patch = [](uint64_t rva, const uint8_t* expected, const uint8_t* bytes, uint32_t size) noexcept {
		return D2RL::Mutations::BytePatchRequest{.structSize = D2RL::Mutations::BytePatchRequestSize, .rva = rva, .expected = expected,
		                                         .expectedSize = size, .bytes = bytes, .size = size};
	};
	const D2RL::Mutations::BytePatchRequest patches[] = {patch(mode, ModeAttack, ModeNeutral, sizeof(ModeNeutral)),
	                                                     patch(mode + ArithmeticAt, ArithmeticStock, call, sizeof(call)),
	                                                     patch(gate, gateStock, gateCall, sizeof(gateCall))};
	if (!GateIsStock() || !PatchBytesTogether(context, patches, std::size(patches))) {
		return false;
	}
	plog::Info("shapeshift rate: PD2's weapon-first formula, cap 175 (form 0x%llx, dual wield gate 0x%llx)",
	           static_cast<unsigned long long>(mode), static_cast<unsigned long long>(gate));
	return true;
}

}  // namespace

static void InstallItemShapeshiftRate(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	rule(PatchShapeshiftRate(context), "shapeshift rate");
}
PD2R_ITEM_RULE(InstallItemShapeshiftRate, 270)
