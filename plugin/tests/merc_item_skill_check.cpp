// A mercenary casts Battle Orders only when it is its own skill, not one a Call to Arms puts on its list (#4008).
#include "../core-rules/merc_ai.cpp"

#include <cstdlib>

namespace {

using namespace d2r::rva;

alignas(8) uint8_t g_game[0x400] {}, g_merc[0x400] {}, g_player[0x400] {}, g_record[0x400] {};
Unit* const Merc = reinterpret_cast<Unit*>(g_merc);
Unit* const Player = reinterpret_cast<Unit*>(g_player);
constexpr int32_t StateBattleOrders = 32, OuterLevel = 2;

// The mercenary's Battle Orders on its skill list: the hireling row sets the base level, an item adds a bonus
struct Listed {
	int32_t base, bonus;
};
Listed g_entry {};
bool g_listed = false, g_buffed = false;
int g_casts = 0, g_stockThinks = 0;

void Check(bool ok, const char* what) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok) {
		std::exit(1);
	}
}
template <typename Fn>
void Bind(sigscan::Entry& entry, Fn fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

auto Owner(Unit*) noexcept -> Unit* { return Player; }
auto Room(Unit*) noexcept -> void* { return g_record; }
auto RoomLevel(void*) noexcept -> int32_t { return OuterLevel; }
auto State(Unit*, int32_t state) noexcept -> int32_t { return state == StateBattleOrders && g_buffed ? 1 : 0; }
auto Near(Unit*, Unit*) noexcept -> int32_t { return 5; }
// D2R 0x33dd40: the list entry, whatever its level
auto Find(Unit* unit, int32_t skill, uint8_t) noexcept -> void* {
	return unit == Merc && skill == SkillBattleOrders && g_listed ? &g_entry : nullptr;
}
auto Level(Unit*, void* skill, int32_t bonus) noexcept -> int32_t {
	const auto* entry = static_cast<const Listed*>(skill);
	return entry->base + (bonus != 0 ? entry->bonus : 0);
}
auto Use(Game*, Unit* unit, uint8_t mode, int32_t skill, Unit*, int32_t, int32_t, uint8_t) noexcept -> int32_t {
	Check(unit == Merc && mode == ModeBattleOrders && skill == SkillBattleOrders, "the cast is the mercenary's Battle Orders");
	++g_casts;
	return 1;
}
void StockThink(Game*, Unit*, uint8_t*) noexcept { ++g_stockThinks; }
auto Record(uint32_t, int32_t) noexcept -> uint8_t* { return g_record; }
auto Stat(Unit*, int32_t, int32_t) noexcept -> int32_t { return 80; }

// One think outside town with nobody buffed: does the mercenary cast?
auto Casts(bool listed, Listed entry) noexcept -> bool {
	g_listed = listed;
	g_entry = entry;
	g_casts = g_stockThinks = 0;
	MercThink(reinterpret_cast<Game*>(g_game), Merc, nullptr);
	Check(g_casts + g_stockThinks == 1, "a think either casts or goes on as D2R's");
	return g_casts == 1;
}

}  // namespace

auto RedirectCall(const D2RL::PluginContext*, const char*, uint32_t, uint64_t, uint64_t*) noexcept -> bool { return false; }

int main() {
	*reinterpret_cast<int32_t*>(g_merc + UnitType) = 1;
	*reinterpret_cast<int16_t*>(g_record + SkAuraState) = StateBattleOrders;
	*reinterpret_cast<uint16_t*>(g_record + SkReqLevel) = 24;
	Bind(d2r::sig::UnitRoom, Room);
	Bind(d2r::sig::RoomLevelId, RoomLevel);
	Bind(d2r::sig::UnitHasState, State);
	Bind(d2r::sig::UnitDistance, Near);
	Bind(d2r::sig::GetUnitSkill, Find);
	Bind(d2r::sig::UnitSkillLevel, Level);
	Bind(d2r::sig::AiUseSkill, Use);
	d2r::api.getSkillRecord = Record;
	d2r::api.unitStat = Stat;
	g_owner = Owner;
	g_thinkOriginal = StockThink;

	Check(Casts(true, {14, 0}), "a Battle Orders Barbarian casts it");
	Check(Casts(true, {14, 3}), "also with a Call to Arms");
	Check(!Casts(false, {}), "another mercenary does not");
	Check(!Casts(true, {0, 4}), "nor with a Call to Arms, whose Battle Orders has no level of its own");
	Check(!Casts(true, {0, 0}), "nor after taking it off, when the skill stays listed at level 0");
	g_buffed = true;
	Check(!Casts(true, {14, 0}), "nobody needs it: no cast");
}
