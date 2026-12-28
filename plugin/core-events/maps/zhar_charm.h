// Zhar's Sanctum's Grand Charms (#3904, first ported in #531): PD2 (0x10376ea0 Zhar, 0x10376dc0 his mini-bosses) forces
// one of the 21 skill tab prefixes on them (0x102e5110). D2R's DropItemAt (0x444680) takes no affix, so native_unique.cpp
// fills the item request itself, as 0x444680 does, and calls ItemSpawn. No engine types here: the host check
// (plugin/tests/zhar_charm_check.cpp) runs it.
#pragma once

#include <cstddef>
#include <cstdint>

namespace zhar_charm {

inline constexpr int32_t ZharLevel = 99, MiniBossLevel = 90;  // PD2's item levels

// One-based magicprefix ids, the data row (from 0, without the `Expansion` divider) plus 1: PD2's set 0x105deb88, then the
// Warlock's three, as every class rolls (docs/features/warlock.md, WL1). tools/tests/test_zhar_charm.py checks the rows.
inline constexpr int32_t SkillTabPrefixes[] = {430, 431, 432, 442, 443, 444, 454, 455, 456, 466, 467, 468,
                                               478, 479, 480, 490, 491, 492, 502, 503, 504, 700, 701, 702};

inline constexpr int32_t QualityMagic = 4, ModeOnFloor = 3;

// D2R's item request, with the fields 0x444680 fills
struct ItemRequest {
	void* dropper = nullptr;
	uint64_t zero08 = 0;
	void* game = nullptr;
	int32_t itemLevel = 0;
	int32_t zero1c = 0;
	int32_t row = 0;  // items row
	int32_t mode = 0;
	int32_t x = 0, y = 0;
	void* room = nullptr;
	uint16_t one = 1;
	uint16_t gameWord = 0;  // the game's u16 at +0x128
	int32_t zero3c = 0;
	int32_t quality = 0;
	uint8_t zero44[0x64] = {};
	int32_t prefix[3] = {};  // a one-based magicprefix id is forced, 0 rolls
	int32_t suffix[3] = {};
	uint64_t flags = 0;
};
static_assert(sizeof(ItemRequest) == 0xc8 && offsetof(ItemRequest, itemLevel) == 0x18 && offsetof(ItemRequest, row) == 0x20 &&
              offsetof(ItemRequest, x) == 0x28 && offsetof(ItemRequest, room) == 0x30 && offsetof(ItemRequest, gameWord) == 0x3a &&
              offsetof(ItemRequest, quality) == 0x40 && offsetof(ItemRequest, prefix) == 0xa8 &&
              offsetof(ItemRequest, suffix) == 0xb4 && offsetof(ItemRequest, flags) == 0xc0);

// A magic item of `row` on the floor with its first prefix forced; its suffix rolls
constexpr auto MagicOnFloor(int32_t row, int32_t itemLevel, int32_t prefix) noexcept -> ItemRequest {
	ItemRequest r;
	r.itemLevel = itemLevel;
	r.row = row;
	r.mode = ModeOnFloor;
	r.quality = QualityMagic;
	r.prefix[0] = prefix;
	return r;
}

}  // namespace zhar_charm
