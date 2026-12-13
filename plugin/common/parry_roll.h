// PD2's Holy Sword parry roll without engine types, so a host check covers it (plugin/tests/parry_roll_check.cpp, #1466).
// PD2 avoid roll 0x103035f0: chance = block chance (cap 75), weapon class 5 (2hs, two-handed swing) parries, as 13
// (ht2, claws) blocks in D2R's avoid (0x44ef70); both give result 0x10.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>

namespace pd2::parry {

inline constexpr int32_t WeaponClass2HS = 5;     // D2R's composit weapon class of a two-handed sword (0-based: hth 0 ... ht2 13)
inline constexpr int32_t WeaponClassHT2 = 13;    // D2R's own block (Assassin claws)
inline constexpr int32_t Cap = 75;               // PD2 0x4b
inline constexpr int32_t LucionMerged = 1129;    // PD2 monstats 1112 (0x458): his hits are parried a third as often
inline constexpr uint32_t ResultBlock = 0x10;

// `raw` is the defender's block chance (D2R 0x450070, passive_weaponblock included); 0 or less never parries
constexpr auto Chance(int32_t raw, bool lucion) noexcept -> int32_t {
	return raw <= 0 ? 0 : (lucion ? std::min(raw, Cap) / 3 : std::min(raw, Cap));
}

// D2R's avoid (0x44ef70) sends a walking or running defender straight to the evade roll and never blocks: player modes 2
// (walk) and 3 (run) (plrmode.txt), monster modes 2 (walk) and 0xf (run) (monmode.txt). PD2 blocks with claws in every
// mode (#1483), so the port rolls the class 13 block itself in exactly these modes; in the others D2R's own block runs.
constexpr auto D2RSkipsBlock(int32_t unitType, int32_t mode) noexcept -> bool {
	return unitType == 0 ? (mode == 2 || mode == 3) : (mode == 2 || mode == 0xf);
}

// Which weapon classes the port rolls PD2's block for: 5 always, 13 only where D2R would skip it
constexpr auto RollsPd2Block(int32_t weaponClass, int32_t unitType, int32_t mode) noexcept -> bool {
	return weaponClass == WeaponClass2HS || (weaponClass == WeaponClassHT2 && D2RSkipsBlock(unitType, mode));
}

// `roll` is the unit's seed roll; PD2 and D2R both test roll % 100 < chance
constexpr auto Parries(int32_t chance, uint32_t roll) noexcept -> bool { return roll % 100 < static_cast<uint32_t>(chance); }

// PD2's no-avoid window (#1482): any avoid (block, evade, dodge, avoid: 0x1e) sets playerdata+0x1c0 = frame + 4, and while
// frame < that the player's avoid roll returns 0 at once (PD2 0x103035f0, players only). D2R has no such field, so the port
// keeps the deadline per game and player. A new game's frames can overlap the old window (#3304).
inline constexpr int32_t WindowFrames = 4;
inline constexpr uint32_t AvoidMask = 0x1e;

class AvoidWindow {
public:
	static constexpr int Slots = 16;  // a game holds 8 players at most; a full table overwrites round-robin (next_ % 16), which 8 players never reach
	struct Player {
		uintptr_t game;
		uint16_t gameId;
		uint32_t unitId;
		constexpr bool operator==(const Player&) const noexcept = default;
	};
	// Only this notification runs on the UI thread. The game thread owns the slots,
	// including any Set still in flight when the session changes (#3304).
	void SessionChanged() noexcept {
		generation_.fetch_add(1, std::memory_order_relaxed);
	}
	auto Blocked(Player player, int32_t frame) noexcept -> bool {
		const auto generation = generation_.load(std::memory_order_relaxed);
		if (generation != seen_) {
			for (auto& e : slots_) {
				e = {};
			}
			next_ = 0;
			seen_ = generation;
		}
		for (const auto& e : slots_) {
			if (e.player == player && Live(e.until, frame)) {
				return true;
			}
		}
		return false;
	}
	constexpr void Set(Player player, int32_t frame) noexcept {
		Entry* pick = nullptr;
		for (auto& e : slots_) {
			if (e.player == player) {
				pick = &e;
				break;
			}
			if (pick == nullptr && !Live(e.until, frame)) {
				pick = &e;
			}
		}
		if (pick == nullptr) {
			pick = &slots_[next_++ % Slots];
		}
		*pick = {player, frame + WindowFrames};
	}

private:
	struct Entry {
		Player player {};
		int32_t until = 0;
	};
	static constexpr auto Live(int32_t until, int32_t frame) noexcept -> bool {
		return until > frame && until - frame <= WindowFrames;
	}
	Entry slots_[Slots] {};
	uint32_t next_ = 0;
	std::atomic<uint64_t> generation_ {0};
	uint64_t seen_ = 0;
};

}  // namespace pd2::parry
