#pragma once

#include "player_store.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string_view>
#include <type_traits>

namespace pd2::combat {

using persistence::LanCounter;
using Totals = persistence::CombatTotals;

constexpr auto SoloTier2(LanCounter boss, int entrants, int tier) noexcept -> LanCounter {
	if (entrants != 1 || tier != 2) return {};
	using enum LanCounter;
	switch (boss) {
	case DiabloClone: return DiabloCloneTier2;
	case Rathma: return RathmaTier2;
	case Lucion: return LucionTier2;
	default: return {};
	}
}

inline constexpr std::string_view KillTypes[] = {
    "all", "dclone", "rathma", "lucion", "ubers", "ancients", "maps", "dungeons", "bosses", "players",
};
inline constexpr char KillUsage[] =
    "Choose the type of kill: /kills all, dclone, rathma, lucion, ubers, ancients, maps, dungeons, bosses, players";

// The SDK channel is length-delimited. Both ends run the Windows x64 plugin.
inline constexpr uint16_t DisplayMessage = 4;
inline constexpr char DisplayPrefix[] = "combat-display ";
enum class View : uint32_t { Deaths = std::size(KillTypes), AllStats, KillUsage, DeathUsage, AllUsage, Unavailable, AccountStats, AccountUsage, AccountUnavailable };
struct Display {
	uint32_t version = 1;
	View view = View::Unavailable;
	int64_t played = 0;
	Totals totals {};
};
static_assert(sizeof(Display) == 168 && std::is_trivially_copyable_v<Display>);

inline auto ReportForGuest(const Display& source) noexcept -> Display {
	if (source.view == View::AllStats) return source;
	Display report;
	report.view = source.view;
	using enum LanCounter;
	struct Range { LanCounter first, last; };
	// KillTypes order followed by the independent deaths view.
	constexpr Range fields[] = {
	    {MonsterKills, MonsterKills}, {DiabloClone, DiabloCloneTier2}, {Rathma, RathmaTier2},
	    {Lucion, LucionTier2}, {UberTristram, UberTristram}, {UberAncients, UberAncients},
	    {MapBosses, MapBosses}, {DungeonBosses, DungeonBosses}, {Andariel, Baal},
	    {PlayerKills, PlayerKills}, {Deaths, Deaths},
	};
	static_assert(std::size(fields) == static_cast<size_t>(View::Deaths) + 1);
	const auto view = static_cast<size_t>(source.view);
	if (view < std::size(fields)) {
		const auto [first, last] = fields[view];
		for (size_t i = static_cast<size_t>(first); i <= static_cast<size_t>(last); ++i) report.totals[i] = source.totals[i];
	}
	return report;
}

inline auto ValidDisplay(const Display& data) noexcept -> bool {
	using enum LanCounter;
	const auto value = [&](LanCounter counter) { return data.totals[static_cast<size_t>(counter)]; };
	return data.version == 1 && static_cast<uint32_t>(data.view) <= static_cast<uint32_t>(View::Unavailable) &&
	       data.played >= 0 && !std::ranges::any_of(data.totals, [](int64_t n) { return n < 0; }) &&
	       data.totals[0] == 0 && value(DiabloCloneTier2) <= value(DiabloClone) &&
	       value(RathmaTier2) <= value(Rathma) && value(LucionTier2) <= value(Lucion) &&
	       value(UberAncients) == 0 && value(PlayerKills) == 0;
}

inline constexpr size_t EnvelopeSize = sizeof(DisplayPrefix) + sizeof(Display);

// These are the three S14 tier boss sets at PD2 0x105deb54, 0x105dea4c, 0x105debcc and the
// dungeon set at 0x105debdc, translated by monstats Id to the port's compiled row numbers.
constexpr auto TierOrDungeon(uint32_t monster) noexcept -> LanCounter {
	using enum LanCounter;
	constexpr uint32_t tierBosses[] = {
	    878, 896, 887, 910, 763, 1013, 767, 932, 1259, 1014,
	    1043, 817, 1042, 911, 901, 980, 899, 1166, 1257, 1260,
	    843, 1015, 900, 826, 1138, 1139, 772, 981,
	};
	constexpr uint32_t dungeonBosses[] = {764, 1017, 1120};
	if (std::ranges::find(tierBosses, monster) != std::end(tierBosses)) return MapBosses;
	if (std::ranges::find(dungeonBosses, monster) != std::end(dungeonBosses)) return DungeonBosses;
	return {};
}

constexpr auto FortifyBoss(uint32_t monster) noexcept -> bool {
	// The remaining two S14 sets are 0x105debb4 (dungeon encounter pieces) and
	// 0x105dea84 (unique map bosses and their minions). Even a non-crediting piece counts once.
	constexpr uint32_t encounterParts[] = {
	    760, 1121, 1122, 1075, 1078, 1079, 1080, 1077, 1113, 1111, 1165, 1183, 1181, 1192, 1191,
	};
	return TierOrDungeon(monster) != LanCounter{} || std::ranges::find(encounterParts, monster) != std::end(encounterParts);
}

// Port of PD2's character report (ProjectDiablo.dll 0x3629c0). Tier 2 is a subset of each solo total.
inline auto FormatKills(std::string_view type, const Totals& totals, char* out, size_t capacity) noexcept -> bool {
	using enum LanCounter;
	const auto n = [&](LanCounter counter) { return static_cast<long long>(totals[static_cast<size_t>(counter)]); };
	struct Line { std::string_view type; const char* label; LanCounter total; LanCounter tier2; };
	static constexpr Line lines[] = {
	    {"all", "Monster Kills", MonsterKills, {}},
	    {"dclone", "Solo Diablo Clone Kills", DiabloClone, DiabloCloneTier2},
	    {"rathma", "Solo Rathma Kills", Rathma, RathmaTier2},
	    {"lucion", "Solo Lucion Kills", Lucion, LucionTier2},
	    {"ubers", "Uber Tristram Kills", UberTristram, {}},
	    {"ancients", "Uber Ancients Kills", UberAncients, {}},
	    {"maps", "Map Boss Kills", MapBosses, {}},
	    {"dungeons", "Dungeon Boss Kills", DungeonBosses, {}},
	    {"players", "Player Kills", PlayerKills, {}},
	};
	if (type == "bosses") {
		std::snprintf(out, capacity, "Act Boss Kills: Andariel: %lld, Duriel: %lld, Mephisto: %lld, Diablo: %lld, Baal: %lld",
		              n(Andariel), n(Duriel), n(Mephisto), n(Diablo), n(Baal));
		return true;
	}
	for (const auto& line : lines) {
		if (line.type != type) continue;
		if (line.tier2 != LanCounter{}) {
			std::snprintf(out, capacity, "%s: %lld, Tier 2: %lld", line.label, n(line.total), n(line.tier2));
		} else {
			std::snprintf(out, capacity, "%s: %lld", line.label, n(line.total));
		}
		return true;
	}
	return false;
}

template<class Reply>
void FormatAllStats(const Totals& totals, const char* name, const char* played, Reply reply, bool account = false) noexcept {
	char line[255];
	std::snprintf(line, sizeof(line), account ? "All Account stats for \xEE\x81\xBE" "4%s" : "All character stats for %s", name);
	reply(line);
	reply(played);
	std::snprintf(line, sizeof(line), "Deaths: %lld", static_cast<long long>(totals[static_cast<size_t>(LanCounter::Deaths)]));
	reply(line);
	for (const auto type : KillTypes) {
		FormatKills(type, totals, line, sizeof(line));
		reply(line);
	}
}

}  // namespace pd2::combat
