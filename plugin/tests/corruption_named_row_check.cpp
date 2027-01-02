// The input test of the corruption roll and markers (common/cube_input_match.h) on fake items: a cubemain row that names a unique
// takes that unique only (#4081). The Reedeemer and Heaven's Light are both unique Mighty Scepters.
#include "cube_input_match.h"

#include <cstdio>
#include <cstring>

namespace {

constexpr int32_t ScepterBase = 211, ScepterType = 24, Redeemer = 389, HeavensLight = 371;
constexpr uint8_t QualityUnique = 7, QualityRare = 6;

struct Item {
	alignas(8) uint8_t unit[0x200] {};
	alignas(8) uint8_t data[0x40] {};
	int32_t quality;

	Item(int32_t q, int32_t row) : quality {q} {
		const uint8_t* at = data;
		std::memcpy(unit + d2r::rva::UnitClassId, &ScepterBase, sizeof(ScepterBase));
		std::memcpy(unit + d2r::rva::UnitData, &at, sizeof(at));
		std::memcpy(data + 0x34, &row, sizeof(row));
	}
};

struct Input {
	uint8_t bytes[10] {};  // flags u16, id i32, quality, qty, named row + 1 u16

	Input(uint16_t flags, int32_t id, uint8_t quality, uint16_t named) {
		std::memcpy(bytes, &flags, 2);
		std::memcpy(bytes + 2, &id, 4);
		bytes[6] = quality;
		std::memcpy(bytes + 8, &named, 2);
	}
};

template <class Fn>
void Fake(sigscan::Entry& entry, Fn* fn) noexcept {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

int g_fail = 0;
void Check(const char* name, const Input& in, Item item, bool matches) {
	const bool ok = pd2::CubeInputMatches(in.bytes, reinterpret_cast<d2r::Unit*>(item.unit)) == matches;
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	g_fail += ok ? 0 : 1;
}

}  // namespace

int main() {
	Fake(d2r::sig::ItemIsType, +[](d2r::Unit*, int32_t type) noexcept -> int32_t { return type == ScepterType; });
	Fake(d2r::sig::ItemQuality, +[](d2r::Unit* unit) noexcept -> int32_t { return reinterpret_cast<Item*>(unit)->quality; });
	Fake(d2r::sig::ItemIsEthereal, +[](d2r::Unit*) noexcept -> int32_t { return 0; });
	Fake(d2r::sig::ItemHasSockets, +[](d2r::Unit*) noexcept -> int32_t { return 0; });

	const Input named(0x41 | 4, ScepterBase, QualityUnique, Redeemer + 1);  // "The Reedeemer,nos", as D2R reads it (0x3e58d0)
	const Input weapon(2 | 4, ScepterType, 0, 0);                           // "weap,nos"
	Check("The Redeemer matches the row that names it", named, {QualityUnique, Redeemer}, true);
	Check("Heaven's Light, the other unique Mighty Scepter, does not", named, {QualityUnique, HeavensLight}, false);
	Check("nor does a rare one", named, {QualityRare, Redeemer}, false);
	Check("the general row takes Heaven's Light", weapon, {QualityUnique, HeavensLight}, true);
	Check("and a rare one", weapon, {QualityRare, -1}, true);
	return g_fail;
}
