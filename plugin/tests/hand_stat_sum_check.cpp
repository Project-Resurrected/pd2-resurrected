// The per-hand stat sum (item/books.cpp HandStatSum): every hit and every pierce roll asks for it, so the weapon is tested only
// against the item types the stat has a layer for, never against every row of itemtypes.txt (#4136). The sum is checked against
// the walk over every row it replaces.
//   cmake --build plugin/build --config Release --target hand_stat_sum_check
#include "../core-rules/item/books.cpp"

#include <array>
#include <map>
#include <set>
#include <string>

namespace {

using Other = pd2::hand_layers::Other;
constexpr int64_t TypeRows = 252;  // itemtypes.txt
constexpr int32_t Javelin = 44, Throwing = 53, Melee = 57, Weapon = 45;
constexpr uint32_t CrushingBlow = 136;

std::array<uint8_t, d2r::rva::TablesItemTypesCount + 8> tableBytes {};
int attackerUnit = 0, weaponUnit = 0, otherUnit = 0, inventoryUnit = 0;
Unit* const attacker = reinterpret_cast<Unit*>(&attackerUnit);
Unit* const weapon = reinterpret_cast<Unit*>(&weaponUnit);
Unit* wielded = weapon;
Unit* hands[2] {};                    // body locations 4 and 5
std::map<int32_t, int32_t> layers;    // the stat's layers on the attacker
std::set<int32_t> weaponTypes;
bool dualWields = false;
int typeTests = 0, failures = 0;

auto Wielded(Unit*) noexcept -> Unit* { return wielded; }
auto Inventory(Unit*, const char*, int32_t) noexcept -> void* { return &inventoryUnit; }
auto BodyItem(void*, int32_t location) noexcept -> Unit* { return hands[location - 4]; }
auto DualWields(Unit*) noexcept -> uint8_t { return dualWields ? 1 : 0; }
auto Bank(Unit*) noexcept -> uint8_t { return 1; }
auto IsType(Unit* item, int32_t type) noexcept -> int32_t {
	++typeTests;
	return item == weapon && weaponTypes.contains(type) ? 1 : 0;
}
auto Entries(Unit*, uint32_t stat, pd2::mapstack::Entry* out, int32_t max) noexcept -> int32_t {
	int32_t count = 0;
	for (const auto& [layer, value] : layers) {
		if (count < max) out[count++] = {layer, static_cast<int32_t>(stat), value, -1};
	}
	return count;
}

// The walk over every item type this file had before
auto EveryType() -> int32_t {
	using namespace pd2::hand_layers;
	Unit* other = hands[0] == weapon ? hands[1] : hands[0];
	const Hands held {.other = other == nullptr ? Other::Empty : other == weapon ? Other::Same : Other::Another,
	                  .twoHanded = weaponTypes.contains(itemrules::ItemType2han), .dualWields = dualWields};
	int32_t sum = 0;
	for (int32_t type = 1; type < TypeRows; ++type) {
		const auto layer = type == itemrules::ItemType2han   ? Layer::TwoHand
		                   : type == itemrules::ItemType1han ? Layer::OneHand
		                                                     : Layer::Other;
		if (Counts(layer, weaponTypes.contains(type), held) && layers.contains(type)) sum += layers[type];
	}
	return sum;
}

// `tests`: the most item type tests the sum may make
void Sum(const std::string& name, int32_t want, int tests) {
	typeTests = 0;
	const int32_t sum = HandStatSum(attacker, CrushingBlow);
	const bool ok = sum == want && (wielded == nullptr || sum == EveryType()) && typeTests <= tests;
	std::printf("%s  %s: %d with %d item type tests\n", ok ? "PASS" : "FAIL", name.c_str(), sum, typeTests);
	failures += ok ? 0 : 1;
}

template <typename Fn> void Bind(sigscan::Entry& entry, Fn fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

}  // namespace

namespace itemrules {
auto DataTables(uint32_t) noexcept -> const uint8_t* { return tableBytes.data(); }
auto StatOf(Unit*, int32_t, int32_t layer) noexcept -> int32_t { return layers.contains(layer) ? layers[layer] : 0; }
}  // namespace itemrules

int main() {
	std::memcpy(tableBytes.data() + d2r::rva::TablesItemTypesCount, &TypeRows, sizeof(TypeRows));
	Bind(d2r::sig::UnitWeapon, Wielded);
	Bind(d2r::sig::UnitInventory, Inventory);
	Bind(d2r::sig::InventoryBodyItem, BodyItem);
	Bind(d2r::sig::DualWieldClass, DualWields);
	Bind(d2r::sig::ItemIsType, IsType);
	Bind(d2r::sig::UnitStatEntries, Entries);
	d2r::api.unitDataFlag = Bank;
	using itemrules::ItemType1han, itemrules::ItemType2han;

	hands[0] = weapon;
	weaponTypes = {Javelin, Throwing, Melee, Weapon, ItemType1han};
	Sum("a stat the attacker does not have", 0, 0);
	layers = {{0, 40}};
	Sum("only the stat's own layer 0, from items", 0, 0);
	layers = {{0, 40}, {Throwing, 25}, {Melee, 7}, {ItemType2han, 30}};
	Sum("a throwing weapon takes its own types' layers", 32, 4);
	layers = {{ItemType1han, 20}, {ItemType2han, 30}};
	Sum("a one-handed weapon takes the 1han layer", 20, 3);
	hands[1] = reinterpret_cast<Unit*>(&otherUnit);
	Sum("and beside another weapon too", 20, 3);
	weaponTypes = {Melee, Weapon, ItemType2han};
	Sum("a two-handed weapon beside another: no 2han layer", 0, 3);
	dualWields = true;
	Sum("held in one hand by a Barbarian: the 1han layer", 20, 3);
	hands[1] = nullptr;
	Sum("in both hands: the 2han layer", 30, 3);
	layers = {{-1, 5}, {static_cast<int32_t>(TypeRows), 9}};
	Sum("a layer past itemtypes.txt counts for nothing", 0, 0);
	layers = {{ItemType2han, 30}};
	wielded = nullptr;
	Sum("no weapon", 0, 0);
	std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
