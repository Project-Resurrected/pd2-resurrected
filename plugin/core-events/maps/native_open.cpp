// Native PD2 maps, B1 (#2360): item spell 16 opens a native PD2 map (docs/research/pd2-native-maps/phase0-runtime.md,
// sections 2 and 3). A right-click on a map in Harrogath opens a red portal to the level its misc `len` names.
//
// Recovered from the old core-maps map_open.cpp (d50c5ecd^, #280): the gates in PD2's order (native_open.h), D2R's
// cube "Red Portal" output with a max of 1 on the shared 'MAPS' key (one map or uber area per game), and the map context
// in D2R's per-game counters (native_map.h's keys), never per process. A refused map stays in the inventory and the
// player gets D2R's "can't do that". The old free-spot gate is left out: PD2 places the portal unchecked, and a portal
// D2R refuses keeps the map through the use-consume patch. A level whose preset DS1 is not installed is refused too
// (phase0-tables.md, lvlprest's plain-install rule): D2R's portal open crashes building it.
//
// Ported from Cartographer (d2r-tools plugins/cartographer/src/engine/portal.cpp, MIT, same owner): both item spell
// dispatchers are hooked at the entries their toolkit signatures find, the use first; the use returns the byte the
// patched item-use handler reads, so a map whose open made no portal is kept (d2r-tools#592). Hooks, not an SDK service:
// no service covers the server's item spell check or use, nor its removal of the used item.
//
// Every other spell goes on to D2R untouched: the uber keys' spell 19 (uber_entry.cpp's table slot 0) and the Almanac's
// spell 18 (core-rules' use slot 14) run from the tables behind these dispatchers.
#include "native_open.h"

#include "entrance_look.h"

#include "native_map.h"
#include "native_stats.h"
#include "part_registry.h"

#include "level_types_v1.h"
#include "log.h"
#include "mod_resources.h"
#include "property_ids.h"

#include <D2RLPlugin/mutations.h>
#include <D2RLPlugin/plugin_communication.h>

#include <atomic>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
using native_open::Refusal;

static_assert(native_open::FirstTierLevel == native_map::FirstLevel);
static_assert(native_open::TierLevels == native_map::LastLevel - native_map::FirstLevel + 1);

constexpr int32_t StatLevel = 12;      // itemstatcost level
constexpr int32_t RiteOfPassage = 39;  // the Ancients
constexpr int32_t CantDoThat = 0x15;

using SpellFn = uint64_t (*)(Game* game, Unit* player, Unit* item, Unit* target) noexcept;
SpellFn g_checkOriginal = nullptr;
SpellFn g_useOriginal = nullptr;
std::atomic<bool> g_gated {false};     // the check hook is in: until then the use leaves maps to D2R
std::atomic<bool> g_keepOnFail {false};  // the use-consume patch is in
uint64_t g_consumeRva = 0;

// Status counters (proof for the game check): checks, refusals per gate, opened, D2R refusals, kept items
std::atomic<uint32_t> g_checks {0}, g_opened {0}, g_failed {0}, g_kept {0};
std::atomic<uint32_t> g_refused[8] {};  // by Refusal
constexpr const char* RefusalText[] = {"", "no map level", "not Hell", "character level under 80",
                                       "Rite of Passage not done in Hell", "not in Harrogath",
                                       "a map or uber area is already open in this game", "its DS1 or level type is not installed"};

// Each map level's lvlprest DS1 names (read once at install) and whether the mod contains them: 0 unchecked, 1 yes, 2 no.
// Every map DS1 is a mod path (pd2r25d/...). Looked up
// once per level on its first map use: the files only change with an install, which needs the game closed.
std::vector<std::string> g_ds1Files[native_open::TierLevels];
std::atomic<uint8_t> g_ds1State[native_open::TierLevels] {};

// core-ui's automap hook answers lvltypes 36+ (pd2r.level-types.v1). Leased lazily: core-ui may load after core-events;
// a miss is retried on the next check.
const D2RL::PluginContext* g_context = nullptr;
D2RL::PluginCommunication::ServiceLease<pd2r::LevelTypesServiceV1> g_typesLease;

auto LevelTypesReady() noexcept -> bool {
	if (!g_typesLease && g_context != nullptr) {
		const D2RL::PluginCommunicationService* communication = nullptr;
		if (g_context->QueryService(&communication) != D2RL::ServiceQueryResult::Success ||
		    !D2RL::HasPluginCommunicationServiceField(communication, D2RL::PluginCommunicationServiceRequiredSize)) {
			return false;
		}
		D2RL::PluginCommunication::Acquire(g_context, communication, pd2r::LevelTypesProvider, pd2r::LevelTypesName,
		                                   pd2r::LevelTypesVersion, sizeof(pd2r::LevelTypesServiceV1), &g_typesLease);
	}
	return g_typesLease.Get() != nullptr;
}

auto Ds1Installed(int32_t level) noexcept -> bool {
	const int32_t i = level - native_open::FirstTierLevel;
	if (i < 0 || i >= native_open::TierLevels) {
		return false;
	}
	if (g_ds1State[i] == 0) {
		bool all = false;
		try {
			const pd2::resources::Reader resources(g_context);
			all = !g_ds1Files[i].empty();
			for (const std::string& name : g_ds1Files[i]) {
				const std::string path = "data/global/tiles/" + name;
				if (!resources.Contains(path)) {
					plog::Warn("native maps: level %d has a missing or unreadable DS1: %s", level, path.c_str());
					all = false;
					break;
				}
			}
		} catch (...) {
			plog::Warn("native maps: could not check DS1 files for level %d", level);
			all = false;
		}
		g_ds1State[i] = all ? 1 : 2;
	}
	return g_ds1State[i] == 1;
}

// Returns how many map levels in the bundled lvlprest.txt name a DS1.
auto LoadDs1Names(const D2RL::PluginContext* context) -> int {
	std::string text;
	if (!propids::ReadExcel(context, "lvlprest.txt", &text)) {
		return 0;
	}
	int named = 0;
	for (int32_t i = 0; i < native_open::TierLevels; ++i) {
		g_ds1Files[i] = native_open::Ds1Files(text, native_open::FirstTierLevel + i);
		named += g_ds1Files[i].empty() ? 0 : 1;
	}
	return named;
}

// The item's misc record when its pSpell is the map spell, else null
auto MapRecord(Game* game, Unit* item) noexcept -> const uint8_t* {
	using namespace d2r::rva;
	if (game == nullptr || item == nullptr) {
		return nullptr;
	}
	const int32_t row = d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitClassOf)(item, __FILE__, __LINE__);
	const auto* record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ItemRecord)(d2r::DataFlag(game), row);
	return record != nullptr && At<int32_t>(record, ItemPSpell) == native_map::MapItemSpell ? record : nullptr;
}

auto MapLevel(Game* game, Unit* player, Unit* item, const uint8_t* record) noexcept -> int32_t {
	return d2r::Engine<int32_t (*)(uint32_t, Unit*, Unit*, uint32_t) noexcept>(d2r::sig::ItemCalc)(
		d2r::DataFlag(game), player, item, At<uint32_t>(record, d2r::rva::ItemLenCalc));
}

// The game's counter for `key` through the resolved GameCounter entry the install gates on; 0 when there is none
auto Counter(Game* game, uint32_t key) noexcept -> int32_t* {
	return d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
		reinterpret_cast<uint8_t*>(game) + d2r::rva::GameCounters, &key);
}

auto CounterValue(Game* game, uint32_t key) noexcept -> int32_t {
	const int32_t* counter = Counter(game, key);
	return counter != nullptr ? *counter : 0;
}

auto RiteDone(Unit* player) noexcept -> bool {
	using namespace d2r::rva;
	const uint8_t* data = d2r::Engine<const uint8_t* (*)(Unit*) noexcept>(d2r::sig::UnitPlayerData)(player);
	void* quests = data != nullptr ? At<void*>(data, PlayerQuests + native_open::Hell * 8) : nullptr;
	return quests != nullptr &&
	       d2r::Engine<int32_t (*)(void*, int32_t, int32_t) noexcept>(d2r::sig::QuestFlag)(quests, RiteOfPassage, 0) != 0;
}

auto RefusalFor(Game* game, Unit* player, int32_t level) noexcept -> Refusal {
	return native_open::RefusalOf({
		.tier = native_open::TierOf(level),
		.difficulty = At<uint8_t>(game, d2r::rva::GameDifficulty),
		.charLevel = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(player, StatLevel, 0),
		.riteDone = RiteDone(player),
		.where = PlayerLevelId(player),
		.openings = CounterValue(game, OpenKey),
		.ds1Installed = native_open::LevelBuilt(level),
	});
}

auto SpellCheck(Game* game, Unit* player, Unit* item, Unit* target) noexcept -> uint64_t {
	const uint8_t* record = player != nullptr ? MapRecord(game, item) : nullptr;
	if (record == nullptr) {
		return g_checkOriginal(game, player, item, target);
	}
	++g_checks;
	const int32_t level = MapLevel(game, player, item, record);
	const Refusal why = RefusalFor(game, player, level);
	if (why == Refusal::None) {
		return 1;
	}
	plog::Info("native map: level %d refused: %s (%u refused this way)", level, RefusalText[static_cast<int>(why)],
	           ++g_refused[static_cast<int>(why)]);
	d2r::Engine<void (*)(Unit*, int32_t, Unit*) noexcept>(d2r::sig::ClientMessage)(player, CantDoThat, player);
	return 0;
}

// Returns the byte the patched item-use handler reads: Remove lets the game use the item up, Keep leaves it
auto SpellUse(Game* game, Unit* player, Unit* item, Unit* target) noexcept -> uint64_t {
	const uint8_t* record = g_gated && player != nullptr ? MapRecord(game, item) : nullptr;
	if (record == nullptr) {
		g_useOriginal(game, player, item, target);
		return native_open::UseConsumeRemove;
	}
	const int32_t level = MapLevel(game, player, item, record);
	// the check passed; gated again in case anything changed in between, so a refusal here keeps the map too
	if (RefusalFor(game, player, level) != Refusal::None) {
		++g_kept;
		return native_open::UseConsumeKeep;
	}
	entrance_look::Opening(game, player, level);  // before D2R builds the entrance on any client (#3523)
	const int32_t opened = d2r::Engine<int32_t (*)(Game*, Unit*, uint32_t, int32_t, int32_t) noexcept>(
		d2r::sig::OpenRedPortal)(game, player, OpenKey, level, 1);
	if (opened == 0) {
		entrance_look::Failed(game, level);
		plog::Warn("native map: no red portal to level %d (D2R refused), %s (%u failed)", level,
		           g_keepOnFail ? "the map is kept" : "the map is used up", ++g_failed);
		g_kept += g_keepOnFail ? 1 : 0;
		return native_open::UseConsumeKeep;
	}
	for (const auto [key, value] : {std::pair {native_map::LevelKey, level}, {native_map::TierKey, native_open::TierOf(level)},
	                                {native_map::OwnerKey, At<int32_t>(player, d2r::rva::UnitIdField)}}) {
		if (int32_t* counter = Counter(game, key); counter != nullptr) {
			*counter = value;  // fetched each time: an insert may move the others
		}
	}
	native_stats::RouteMapStats(game, item, level);  // B2 (#2361): the map's stats, while the item is still here
	plog::Info("native map: red portal to level %d (tier %d), %u opened", level, native_open::TierOf(level), ++g_opened);
	return native_open::UseConsumeRemove;
}

// The item-use handler's removal test right after its ItemSpellUse call (native_open.h), found by signature and
// patched through MutationService, never hooked: map_events.cpp owns the handler's entry. Off on no unique match, other
// bytes than recorded, or a refused commit; the check still keeps every refused map then.
auto PatchUseConsume(const D2RL::PluginContext* context) noexcept -> bool {
	if (sigscan::ScanUnique(context->exeBase, native_open::UseConsumeSignature, 0, &g_consumeRva) != 1) {
		return false;
	}
	const auto* live = reinterpret_cast<const uint8_t*>(context->exeBase + g_consumeRva);
	uint8_t patch[native_open::UseConsumePatchSize] = {};
	const D2RL::MutationService* mutations = nullptr;
	if (!native_open::MakeUseConsumePatch(live, patch) ||
	    context->QueryService(&mutations) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceRequiredSize)) {
		return false;
	}
	D2RL::Mutations::TransactionHandle transaction = 0;
	if (mutations->beginTransaction(context, &transaction) != D2RL::Mutations::Result::Success) {
		return false;
	}
	const D2RL::Mutations::BytePatchRequest request {.structSize = D2RL::Mutations::BytePatchRequestSize,
	                                                 .rva = g_consumeRva,
	                                                 .expected = live,
	                                                 .expectedSize = native_open::UseConsumePatchSize,
	                                                 .bytes = patch,
	                                                 .size = native_open::UseConsumePatchSize};
	D2RL::Mutations::OperationHandle operation = 0;
	D2RL::Mutations::CommitResult result {.structSize = D2RL::Mutations::CommitResultSize};
	if (mutations->stageBytePatch(context, transaction, &request, &operation) != D2RL::Mutations::Result::Success ||
	    mutations->commit(context, transaction, &result) != D2RL::Mutations::Result::Success ||
	    result.result != D2RL::Mutations::Result::Success) {
		mutations->cancelTransaction(context, transaction);
		return false;
	}
	return true;
}

void InstallNativeOpenPart(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	using sigscan::State;
	if (d2r::sig::ItemSpellCheck.state != State::Ok || d2r::sig::ItemSpellUse.state != State::Ok ||
	    d2r::sig::OpenRedPortal.state != State::Ok || d2r::sig::GameCounter.state != State::Ok) {
		std::snprintf(report, size, "FAILED (a signature is unresolved), maps stay closed");
		return;
	}
	// The use first: with only the check, D2R's use would take a map that passed and open nothing
	const bool use = context->InstallInlineHook(d2r::sig::ItemSpellUse.rva, d2r::rva::ItemSpellUseEntry,
	                                            sizeof(d2r::rva::ItemSpellUseEntry), SpellUse, &g_useOriginal);
	const bool check = use && context->InstallInlineHook(d2r::sig::ItemSpellCheck.rva, d2r::rva::ItemSpellCheckEntry,
	                                                     sizeof(d2r::rva::ItemSpellCheckEntry), SpellCheck,
	                                                     &g_checkOriginal);
	const int named = LoadDs1Names(context);
	g_gated = check;
	g_keepOnFail = check && PatchUseConsume(context);
	std::snprintf(report, size, "item spell %d%s, use-consume patch at 0x%llx%s, %d map levels name a DS1",
	              native_map::MapItemSpell, check ? "" : use ? " FAILED (check bytes differ)" : " FAILED (use bytes differ)",
	              static_cast<unsigned long long>(g_consumeRva), g_keepOnFail ? "" : " off (a refused portal uses the map up)",
	              named);
}

void NativeOpenCounters(char* out, size_t size) noexcept {
	std::snprintf(out, size,
	              "native map checks %u, refused: no map %u, not Hell %u, level %u, rite %u, town %u, open %u, no DS1 %u; "
	              "opened %u, D2R refused %u, kept %u",
	              g_checks.load(), g_refused[1].load(), g_refused[2].load(), g_refused[3].load(), g_refused[4].load(),
	              g_refused[5].load(), g_refused[6].load(), g_refused[7].load(), g_opened.load(), g_failed.load(),
	              g_kept.load());
}

// Order 6: right after nativemaps (5), which logs the signatures this part reads
parts::PartReg r6(6, "nativeopen", InstallNativeOpenPart);
parts::CountersReg c6(6, NativeOpenCounters);

}  // namespace

namespace native_map {

auto NativeMapLevel(Game* game) noexcept -> int32_t {
	return game != nullptr ? CounterValue(game, LevelKey) : 0;
}

auto NativeMapOpen(Game* game) noexcept -> bool {
	return NativeMapLevel(game) != 0;
}

auto NativeMapTier(int32_t level) noexcept -> int32_t {
	return native_open::TierOf(level);
}

}  // namespace native_map

auto native_open::LevelBuilt(int32_t level) noexcept -> bool {
	return Ds1Installed(level) && (!native_open::OnMapType(level) || LevelTypesReady());
}
