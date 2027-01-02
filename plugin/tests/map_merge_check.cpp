// The stacking rule (core-rules/item/map_items.cpp) on fake items: which maps, quivers and throwing weapons may merge.
#include "../core-rules/item/map_items.cpp"

#include <map>
#include <utility>

namespace {

constexpr int32_t QualityRare = 6;
constexpr int32_t SkirmishMode = 546, PlayerVelocity = 510;  // what the Fortify rows of cubemain.txt add

struct Item {
	int32_t quality = d2r::rva::QualityNormal;
	int32_t type = d2r::rva::ItemTypeMap;
	std::map<std::pair<int32_t, int32_t>, int32_t> stats;  // (stat, layer) to value
	alignas(8) uint8_t data[0x40] {};

	auto Get() noexcept -> Unit* { return reinterpret_cast<Unit*>(this); }
};
auto Of(Unit* unit) noexcept -> Item& { return *reinterpret_cast<Item*>(unit); }

auto IsType(Unit* unit, int32_t type) noexcept -> int32_t { return type == Of(unit).type ? 1 : 0; }
auto StatValue(Unit* unit, int32_t stat, int32_t layer) noexcept -> int32_t {
	const auto found = Of(unit).stats.find({stat, layer});
	return found != Of(unit).stats.end() ? found->second : 0;
}
auto Quality(Unit* unit) noexcept -> int32_t { return Of(unit).quality; }
auto Data(Unit* unit) noexcept -> uint8_t* { return Of(unit).data; }
auto Entries(Unit* unit, uint32_t stat, pd2::mapstack::Entry* out, int32_t max) noexcept -> int32_t {
	int32_t n = 0;
	for (const auto& [key, value] : Of(unit).stats) {
		if (key.first == static_cast<int32_t>(stat) && n < max) {
			out[n++] = {key.second, key.first, value, 0};
		}
	}
	return n;
}
auto NativeSaysYes(Unit*, Unit*) noexcept -> int32_t { return 1; }

template <class Fn>
void Fake(sigscan::Entry& entry, Fn* fn) noexcept {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

auto Map(int32_t quantity) -> Item {
	Item map;
	map.stats[{d2r::rva::StatMapLevel, 0}] = 87;
	map.stats[{d2r::rva::StatQuantity, 0}] = quantity;
	return map;
}
auto Fortified(int32_t quantity) -> Item {
	Item map = Map(quantity);
	map.stats[{SkirmishMode, 0}] = 50;
	map.stats[{PlayerVelocity, 0}] = 30;
	return map;
}
auto Forced(int32_t quantity) -> Item {
	Item map = Map(quantity);
	map.stats[{d2r::rva::StatMapForceEvent, 1}] = 63;
	return map;
}
// A white quiver; the "+1 to All Skills" outcome of the quiver corruptions in cubemain.txt (corrupt 50, allskills 1)
constexpr int32_t TypeBowQuiver = 5, StatAllSkills = 127;
auto Quiver(int32_t quantity) -> Item {
	Item quiver;
	quiver.type = TypeBowQuiver;
	quiver.stats[{d2r::rva::StatQuantity, 0}] = quantity;
	return quiver;
}
auto Corrupted(int32_t quantity) -> Item {
	Item quiver = Quiver(quantity);
	quiver.stats[{StatCorrupted, 0}] = 50;
	quiver.stats[{StatAllSkills, 0}] = 1;
	return quiver;
}

int g_fail = 0;
void Check(const char* name, Item a, Item b, bool merges) {
	const bool ok = (MapStackEqual(a.Get(), b.Get()) != 0) == merges && (MapStackEqual(b.Get(), a.Get()) != 0) == merges;
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	g_fail += ok ? 0 : 1;
}

}  // namespace

int main() {
	Fake(d2r::sig::ItemIsType, &IsType);
	Fake(d2r::sig::ItemQuality, &Quality);
	Fake(d2r::sig::UnitItemData, &Data);
	Fake(d2r::sig::UnitStatEntries, &Entries);
	Fake(d2r::sig::UnitStat, &StatValue);
	g_stackEqualOriginal = &NativeSaysYes;

	Check("plain maps stack", Map(1), Map(3), true);
	Check("maps with the same forced event stack, as before", Forced(1), Forced(2), true);
	Check("a forced event does not go into a plain stack", Forced(1), Map(2), false);
	Check("a fortified map does not go into a plain stack", Fortified(1), Map(2), false);
	// A split or a use from the stack would lose Fortify
	Check("two fortified maps do not stack", Fortified(1), Fortified(1), false);
	Item rare = Map(1), rare2 = Map(1);
	rare.quality = rare2.quality = QualityRare;
	Check("rare maps do not stack", rare, rare2, false);
	Item magic = Map(1), magic2 = Map(1);
	magic.quality = magic2.quality = MapQualityMagic;
	Check("magic maps do not stack", magic, magic2, false);
	Check("a magic map does not go into a plain stack", magic, Map(2), false);
	magic.type = magic2.type = ItemTypeAllMaps;  // a T4 or T5 map, outside cmap
	Check("magic T4 and T5 maps do not stack", magic, magic2, false);
	Check("plain quivers stack, as before", Quiver(150), Quiver(200), true);
	Check("a corrupted quiver does not go into a plain one", Corrupted(150), Quiver(200), false);
	Check("two corrupted quivers do not stack", Corrupted(150), Corrupted(200), false);
	return g_fail;
}
