// D2R's own Chronicle rewards in the Cosmetics tab: the backlight (state 218), the footsteps (state 219) and the gold
// town portal (state 220, variant 1). docs/research/cosmetics/inventory-tab-prototype.md ("Native Chronicle rewards") has the engine chain.
// D2R keeps each reward as a profile setting that the stock client sends to the server as command 0x65; the server
// sets the state only for a player with that Chronicle category complete. PD2R keeps one choice per character, so the setting follows the bound character:
// the client writes the setting when the choice changes and sends 0x65 when the state differs. The Cosmetics tab is the
// one place to equip: the stock Chronicle panel's reward ticks are hidden (tab.cpp), and a setting changed anyway is
// written back to the stored choice. Pure, so a host check covers it (cosmetics_tab_check.cpp).
#pragma once

#include <cstdint>

namespace pd2::chronicle {

// D2RCore 1.4.0's reward table (D2RCore.dll 0x795300): the Chronicle category, the state, the profile setting.
struct Reward {
	uint8_t category;
	int state;
	const char* setting;
};
inline constexpr Reward Backlight {1, 218, "Uniques Reward"};
inline constexpr Reward Footsteps {0, 219, "Sets Reward"};
inline constexpr Reward Portal {2, 220, "Runewords Reward"};

// One reward's state for the bound character. adopted: a choice saved but not yet read back.
struct Mirror {
	int applied = -1;
	int seen = -1;
	int adopted = -1;
	uint64_t adoptUntil = 0;
	uint64_t sendAfter = 0;
};

struct Input {
	int choice;        // the loaded choice; -1 unread
	bool stored;       // false: never chosen, so take what the profile shows now
	int native;        // the choice that means this reward
	int off;           // the choice a first sync or an unticked reward records
	bool hostOwned;    // the host sets this state for the choice (Black Invader, Archangel's Wake), so the client never asks
	bool unlocked;     // the Chronicle category is complete
	int setting;       // the profile setting, 0 or 1
	bool stateOn;      // the local player has the state
};

// What to do this tick: save a choice (adopt), write the setting, ask the server for the state (send).
struct Step {
	int adopt = -1;
	int setting = -1;
	int send = -1;
};

inline constexpr uint64_t RetryMs = 3000, ResendMs = 2000;

inline auto Decide(Mirror& m, const Input& in, uint64_t now) noexcept -> Step {
	Step step;
	if (in.choice < 0) return step;
	if (!in.stored) {
		if (m.adopted < 0 || now >= m.adoptUntil) {
			m.adopted = step.adopt = in.unlocked && in.setting == 1 ? in.native : in.off;
			m.adoptUntil = now + RetryMs;
		}
		return step;
	}
	if (m.adopted >= 0) {
		if (in.choice != m.adopted && now < m.adoptUntil) return step;  // no state request before it loads
		m.applied = in.choice == m.adopted ? in.choice : -1;  // a refused save: the stored choice wins again
		m.seen = in.setting;
		m.adopted = -1;
	}
	const bool want = in.unlocked && in.choice == in.native;
	if (in.choice != m.applied) {
		m.applied = in.choice;
		if (in.unlocked && in.setting != static_cast<int>(want)) step.setting = want;
		m.seen = in.unlocked ? want : in.setting;
	} else if (in.unlocked && in.setting != m.seen) {
		step.setting = want;  // changed outside the tab: the stored choice wins
		m.seen = want;
	}
	if (!in.hostOwned && in.unlocked && in.stateOn != want && now >= m.sendAfter) {
		step.send = want;
		m.sendAfter = now + ResendMs;
	}
	return step;
}

// PD2R missile row, client-side only. Sample actual movement, never interpolate jumps or emit while idle.
inline constexpr int GenesisPrint = 1128;
inline constexpr int AngelicPrint = 1129;
struct Trail {
	int x = 0, y = 0;
	uint64_t next = 0;

	auto Step(int mode, int px, int py, uint64_t now) noexcept -> bool {
		const bool walking = mode == 2 || mode == 6;  // walk, town walk
		if (!walking && mode != 3) {
			*this = {};
			return false;
		}
		if ((x == px && y == py) || now < next) return false;
		x = px;
		y = py;
		next = now + (walking ? 240 : 160);
		return true;
	}
};

// Rebuild from the synchronized player set each sample. Removal, leaving range and disconnect
// discard the old position without retaining any engine pointers.
struct Trails {
	struct Entry { uint32_t id; Trail trail; };
	Entry entries[16] {};
	unsigned count = 0;

	auto Sample(const Trails& previous, uint32_t id, int mode, int x, int y, uint64_t now) noexcept -> bool {
		if (count == 16) return false;
		auto& entry = entries[count++];
		entry.id = id;
		for (unsigned i = 0; i < previous.count; ++i)
			if (previous.entries[i].id == id) entry.trail = previous.entries[i].trail;
		return entry.trail.Step(mode, x, y, now);
	}
};
// The prints this client drew, by unit and id. A print's missile lives 60 frames (2.4 s), past its last spark (2 s), as
// the effect ends with it. At most 16 walkers leave one per 160 ms.
struct Prints {
	static constexpr uint64_t LifeMs = 3000;
	struct Entry { const void* unit; uint32_t id; uint64_t until; };
	Entry made[16 * (LifeMs / 160 + 1)] {};
	unsigned next = 0;

	void Add(const void* unit, uint32_t id, uint64_t now) noexcept { made[next++ % (sizeof(made) / sizeof(made[0]))] = {unit, id, now + LifeMs}; }
	auto Has(const void* unit, uint32_t id, uint64_t now) const noexcept -> bool {
		for (const auto& e : made)
			if (unit && e.unit == unit && e.id == id && now < e.until) return true;
		return false;
	}
};
inline constexpr int PrintDo = 81;  // the pCltDoFunc of both print rows: ends a print this client did not draw
void DrawLooks() noexcept;  // the footprints and Wings of every visible player whose right to them this client knows
auto WakeShown(const char* opener) noexcept -> bool;  // portal_state.h WakeService

// The UI thread, while a character is bound: run the three rewards (chronicle.cpp).
void Tick() noexcept;
// The class letter of D2R's per-class reward animations (ChronicleReward_Aura_<letter>), or 0 without a player.
auto ClassLetter() noexcept -> char;
// The local player's level and Chronicle completion, for the tab. False without a player or the engine calls.
struct Progress {
	bool valid = false;
	int level = 0;
	bool backlight = false;
	bool portal = false;
	bool footsteps = false;
};
auto ReadProgress() noexcept -> Progress;
auto Resolve(uintptr_t exeBase, char* report, size_t size) noexcept -> bool;

}  // namespace pd2::chronicle
