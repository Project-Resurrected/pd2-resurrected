#pragma once

// Solo Uber clears (#3509; spec docs/features/season-challenges/README.md, keys fact-keys.tsv). Pure helpers: which
// arena a level is, which death completes an encounter, and who the host saw in each arena since it last completed.

#include <cstdint>
#include <string>
#include <string_view>

namespace pd2::alpha {

enum class Uber : uint8_t { Tristram, DiabloClone, Rathma, Lucion, Ancients, None };

inline constexpr const char* ClearKeys[] = {
    "clear:ubertristram", "clear:dclone", "clear:rathma", "clear:lucion", "clear:colossalancients"};

// The port's arena levels. Colossal Summit is D2R's own five-statue arena; PD2's Uber Ancients map (168) stays cut.
constexpr auto ArenaOf(int32_t level) noexcept -> Uber {
	switch (level) {
	case 136: return Uber::Tristram;
	case 170: return Uber::DiabloClone;
	case 224: case 225: case 226: return Uber::Rathma;
	case 227: return Uber::Lucion;
	case 137: return Uber::Ancients;
	default: return Uber::None;
	}
}

// Ancients (colossal1-3) bit, 0 for any other row.
constexpr auto AncientBit(uint32_t row) noexcept -> int32_t {
	return row == 745 ? 1 : row == 746 ? 2 : row == 747 ? 4 : 0;
}

// Marks `bit` in a game's mask; true only on the death that fills it, so a multi-boss encounter closes once.
constexpr auto CloseMask(int32_t& mask, int32_t bit, int32_t full) noexcept -> bool {
	if (!bit || (mask & bit)) return false;
	mask |= bit;
	return mask == full;
}

// The encounter a death in `level` completes, or None. `closing`: the death fills its encounter's mask (the third
// Tristram prime, the final Rathma pair, the third Ancient); single bosses always close.
constexpr auto Completes(uint32_t row, int32_t level, bool closing) noexcept -> Uber {
	const auto arena = ArenaOf(level);
	const auto want = row == 806 ? Uber::DiabloClone : row == 1129 ? Uber::Lucion
	    : (row == 704 || row == 705 || row == 709) && closing ? Uber::Tristram
	    : (row == 952 || row == 953) && closing ? Uber::Rathma
	    : AncientBit(row) && closing ? Uber::Ancients : Uber::None;
	return want == arena ? arena : Uber::None;
}

// Everyone seen in each arena since its last completion, by `who`: the verified character identity, so a soloist who
// leaves and rejoins stays one player; without one, that join's client and unit, so a rejoin counts as a second player.
// Never the character name: after its owner leaves, another save of that name can join (engine-questions.md §3).
struct ArenaWatch {
	struct Seen {
		std::string who;
		uint32_t unit;  // the latest sighting's unit, for a guest's credit
		bool local;     // the host's own character
		bool crowded;   // a second player was seen
	};
	Seen arenas[5] {};

	void See(int32_t level, std::string_view who, uint32_t unit, bool local) {
		const auto arena = ArenaOf(level);
		if (arena == Uber::None || who.empty()) return;
		auto& seen = arenas[static_cast<size_t>(arena)];
		if (seen.who.empty()) seen.who = who;
		else if (seen.who != who) seen.crowded = true;
		if (!seen.crowded) {
			seen.unit = unit;
			seen.local = local;
		}
	}

	// The soloist of a completed encounter (true and `out` set) or nobody. The arena starts over either way.
	auto Complete(Uber uber, Seen& out) -> bool {
		if (uber == Uber::None) return false;
		auto& seen = arenas[static_cast<size_t>(uber)];
		const bool solo = !seen.who.empty() && !seen.crowded;
		if (solo) out = seen;
		seen = {};
		return solo;
	}
};

}  // namespace pd2::alpha
