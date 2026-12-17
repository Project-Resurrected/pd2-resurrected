// PD2's Alternative Item Skins: 23 uniques can drop with a rare alternate inventory skin. PD2 S14 hard-codes the table in
// ProjectDiablo.dll (static RE, 2026-12-16; not in pd2data.mpq): on a treasure class drop of a table unique, a hit is
// `SEED_Roll(dropping unit's seed) % N == 0` (N per item below), and the item gets property shiny-appearance (stat
// item_shiny_appearance) = 5 for the five "Anniversary Edition" items, 1 for the rest. The client then draws the item with
// its pd2r_alt_* HD sprite instead of its uniques.json art, with no inventory colour transform.
//
// - Roll (server): no PluginSDK service reports a fresh drop or adds a saved stat to an existing item (lifecycle's
//   MonsterDeathListener runs after the drop; ItemEdit has no stats; StatService writes the base list, which items do not
//   save). So the one CALL of DropItemAt inside TreasureClassDropCore (93847: 0x4410c7) is redirected: TC drops only
//   (monsters, bosses, chests, quests), never vendors, gambling, the cube or imbue, as in PD2. core-events' DropItemAt
//   entry hook still runs: the original call target is its hooked entry. The stat goes on the item's saved magic list with
//   D2R's ApplyCubeMod, as core-events' CorruptItem does for corruption on a fresh drop.
// - Sprite (client): the item HD sprite path resolver calls the uniques.json/sets.json name lookup once per draw (93847:
//   CALL at 0xc787f, (asset manager, item) -> name like "helmet/cap_hat", appended to "items/" + the category dir). No
//   service draws items, so that one call is redirected, through a small stub: an identified alt-skinned item gets its
//   alt name, in the same form, and the stub tells the resolver to use it even when the row names no invfile.
// - Colour: dye_tint.cpp's colour lookup returns no palette shift during an AltSkinned() item's HD draw, so the baked
//   alternate shows its own colours; the sprite part installs only when dye_tint's draw hooks are in.
// - Tooltip: PD2 prints "Anniversary Edition" on the value-5 items only. SharedEventService item tooltip listener +
//   ItemService::getItemDetails, no hook.
// Unique rows resolve by name from the mod's uniqueitems.txt at install (D2R numbers them by row, skipping "Expansion");
// the ids below are the fallback when the table cannot be read, and tools/tests/test_alt_skins.py checks them.
#include "shared.h"
#include "corruption_lines.h"
#include "property_ids.h"

#include <D2RLPlugin/item.h>
#include <D2RLPlugin/shared_events.h>

#include <array>
#include <map>
#include <vector>

namespace {

struct Skin {
	const char* row;         // uniqueitems.txt index (name)
	int32_t id;              // its row number in PD2R's uniqueitems.txt, used when the table cannot be read
	int32_t n;               // PD2's odds: 1 in n TC drops of this unique gets the skin
	int32_t value;           // PD2's item_shiny_appearance value (5: "Anniversary Edition" tooltip line)
	const char* sprites[3];  // under data/hd/global/ui/items/ (no extension: .sprite and .lowend.sprite both ship);
	                         // three for Ormus' Robes: fire, cold, lightning by its skill's element
};

// alt-skins table: PD2 S14 ProjectDiablo.dll's 23 entries (unique, PD2R row, 1 in N, stat value, sprite)
constexpr Skin Skins[] = {
    {"Mang Song's Lesson", 322, 40, 5, {"weapon/staff/pd2r_alt_mang_songs_lesson"}},
    {"Earthshifter", 385, 50, 1, {"weapon/hammer/pd2r_alt_earth_shifter"}},
    {"Herald of Zakarum", 285, 50, 1, {"armor/shield/pd2r_alt_herald_of_zakarum"}},
    {"Giantskull", 379, 60, 1, {"armor/helmet/pd2r_alt_giant_skull"}},
    {"Ribcracker", 184, 60, 1, {"weapon/staff/pd2r_alt_ribcracker"}},
    {"Headhunter's Glory", 390, 60, 1, {"armor/shield/pd2r_alt_head_hunters_glory"}},
    {"Wartraveler", 240, 60, 1, {"armor/boot/pd2r_alt_war_traveler"}},
    {"Stormspire", 264, 60, 1, {"weapon/polearm/pd2r_alt_stormspire"}},
    {"The Grandfather", 261, 60, 1, {"weapon/sword/pd2r_alt_the_grandfather"}},
    {"Ormus' Robes", 358, 60, 1,
     {"armor/armor/pd2r_alt_ormus_robes_fire", "armor/armor/pd2r_alt_ormus_robes_cold",
      "armor/armor/pd2r_alt_ormus_robes_lightning"}},
    {"Medusa's Gaze", 349, 80, 1, {"armor/shield/pd2r_alt_medusas_gaze"}},
    {"Guardian Angel", 218, 80, 1, {"armor/armor/pd2r_alt_guardian_angel"}},
    {"Stormshield", 253, 90, 5, {"armor/shield/pd2r_alt_stormshield"}},
    {"Buriza-Do Kyanon", 198, 100, 1, {"weapon/bow/pd2r_alt_buriza_do_kyanon"}},
    {"Harlequin Crest", 248, 110, 5, {"armor/helmet/pd2r_alt_harlequin_crest"}},
    {"Fleshripper", 304, 110, 1, {"weapon/knife/pd2r_alt_fleshripper"}},
    {"Shaftstop", 215, 130, 5, {"armor/armor/pd2r_alt_shaftstop"}},
    {"Fenris", 487, 140, 5, {"armor/pelt/pd2r_alt_fenris"}},
    {"String of Ears", 242, 140, 1, {"armor/belt/pd2r_alt_string_of_ears"}},
    {"The Spirit Shroud", 209, 140, 1, {"armor/armor/pd2r_alt_spirit_shroud"}},
    {"Chance Guards", 104, 160, 1, {"armor/glove/pd2r_alt_chance_guards"}},
    {"Venom Grip", 232, 160, 1, {"armor/glove/pd2r_alt_venom_grip"}},
    {"Hellslayer", 254, 160, 1, {"weapon/axe/pd2r_alt_hellslayer"}},
};
constexpr size_t SkinCount = std::size(Skins);

// Ormus' Robes' sorceress skills (item/ormus.cpp SorceressSkills; skills.txt EType, as PD2 reads it) -> sprite 0 fire,
// 1 cold, 2 lightning.
constexpr int32_t OrmusSkills[][2] = {
    {36, 0}, {47, 0}, {46, 0}, {51, 0}, {56, 0}, {455, 0}, {62, 0}, {448, 0},  // fire
    {39, 1}, {45, 1}, {44, 1}, {55, 1}, {59, 1}, {441, 1}, {64, 1},            // cold
    {38, 2}, {49, 2}, {48, 2}, {53, 2}, {43, 2},                               // lightning
};
constexpr uint32_t StatSingleSkill = 107;  // item_singleskill: Ormus' Robes' skill is its layer

constexpr uint32_t UnitTypeItem = 4;
constexpr int UnitTypeAt = 0x0, ItemFileIndexAt = 0x34;  // unit type; the item data's UniqueItems row
constexpr int32_t QualityUnique = 7;
constexpr uint32_t ItemIdentified = 0x10;
constexpr int32_t AnniversaryValue = 5;

// PD2's StrAnniversaryEdition line, plain: the SDK tooltip listener parses no colour code (every lead printed literally
// in game)
constexpr char TooltipLine[] = "Anniversary Edition";

using DropItemAtFn = Unit* (*)(Game* game, Unit* source, int32_t row, int32_t quality, int32_t index, uint32_t flags) noexcept;
using UniqueNameFn = const char* (*)(void* assets, Unit* item) noexcept;

DropItemAtFn g_dropOriginal = nullptr;
UniqueNameFn g_nameOriginal = nullptr;
std::array<int32_t, SkinCount> g_rows {};  // resolved uniqueitems row per skin, -1 off
int32_t g_stat = -1;                       // item_shiny_appearance
int32_t g_property = -1;                   // shiny-appearance
const D2RL::ItemService* g_items = nullptr;
bool g_spriteOn = false;  // the sprite redirect is in: only then does the colour transform go

auto UnitStatOf(Unit* unit, uint32_t stat, uint32_t layer) noexcept -> int32_t {
	const auto fn = d2r::Engine<int32_t (*)(Unit*, uint32_t, uint32_t) noexcept>(d2r::sig::UnitStat);
	return fn != nullptr ? fn(unit, stat, layer) : 0;
}

// The table entry of a unique item unit, or null.
auto SkinOf(Unit* item) noexcept -> const Skin* {
	if (item == nullptr || At<uint32_t>(item, UnitTypeAt) != UnitTypeItem) {
		return nullptr;
	}
	const auto quality = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::ItemQuality);
	const auto* data = At<const uint8_t*>(item, d2r::rva::UnitData);
	if (quality == nullptr || data == nullptr || quality(item) != QualityUnique) {
		return nullptr;
	}
	const auto file = At<int32_t>(data, ItemFileIndexAt);
	for (size_t i = 0; i < SkinCount; ++i) {
		if (g_rows[i] == file) {
			return &Skins[i];
		}
	}
	return nullptr;
}

auto ValueOf(Unit* item) noexcept -> int32_t {
	return g_stat >= 0 ? UnitStatOf(item, static_cast<uint32_t>(g_stat), 0) : 0;
}

// The resolver's form of a sprite path: without the category folder ("armor/" or "weapon/"), which it adds itself.
auto LookupName(const char* path) noexcept -> const char* {
	const char* slash = std::strchr(path, '/');
	return slash != nullptr ? slash + 1 : path;
}

// The sprite of an alt-skinned item, or null.
auto AltSprite(Unit* item) noexcept -> const char* {
	const Skin* skin = SkinOf(item);
	if (skin == nullptr || ValueOf(item) <= 0) {
		return nullptr;
	}
	if (skin->sprites[1] == nullptr) {
		return skin->sprites[0];
	}
	for (const auto& [skill, element] : OrmusSkills) {  // Ormus' Robes; fire when no listed skill is on the item
		if (UnitStatOf(item, StatSingleSkill, static_cast<uint32_t>(skill)) != 0) {
			return skin->sprites[element];
		}
	}
	return skin->sprites[0];
}

// --- Roll -----------------------------------------------------------------------------------------------------------
auto AltDrop(Game* game, Unit* source, int32_t row, int32_t quality, int32_t index, uint32_t flags) noexcept -> Unit* {
	Unit* const item = g_dropOriginal(game, source, row, quality, index, flags);
	const Skin* skin = source != nullptr && g_property >= 0 ? SkinOf(item) : nullptr;
	const auto seedOf = d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::UnitSeed);
	const auto apply = d2r::Engine<void (*)(Unit*, int32_t*) noexcept>(d2r::sig::ApplyCubeMod);
	if (skin == nullptr || seedOf == nullptr || apply == nullptr || ValueOf(item) > 0) {
		return item;
	}
	uint32_t* const seed = seedOf(source);
	if (seed == nullptr || d2r::RandomBelow(seed, static_cast<uint32_t>(skin->n)) != 0) {  // PD2: SEED_Roll % N == 0
		return item;
	}
	int32_t property[4] = {g_property, 0, skin->value, skin->value};
	apply(item, property);
	return item;
}

// --- Sprite ---------------------------------------------------------------------------------------------------------
// The resolver (93847: 0xc7670) uses the looked-up name only when the unique row or its base names an inventory file
// (r12b, set from uniqueitems invfile or items uniqueinvfile); 13 of the table's rows have neither, so their name was
// dropped. AltNameStub sets r12b when *alt comes back true, so the alternate draws for those rows too; a normal copy of
// the same item keeps the native path.
auto AltNameGate(void* assets, Unit* item, bool* alt) noexcept -> const char* {
	const char* const name = g_nameOriginal(assets, item);
	if (!AltSkinned(item)) {
		return name;
	}
	*alt = true;
	return LookupName(AltSprite(item));
}

// sub rsp,38 / mov byte [rsp+30],0 / lea r8,[rsp+30] / call [AltNameGate] / cmp byte [rsp+30],0 / je +3 / mov r12b,1 /
// add rsp,38 / ret / &AltNameGate. r12 is read only at 0xc7910 and reloaded at 0xc795a before the resolver returns.
constexpr uint8_t AltNameStub[] = {0x48, 0x83, 0xec, 0x38, 0xc6, 0x44, 0x24, 0x30, 0x00, 0x4c, 0x8d, 0x44, 0x24, 0x30,
                                   0xff, 0x15, 0x0f, 0x00, 0x00, 0x00, 0x80, 0x7c, 0x24, 0x30, 0x00, 0x74, 0x03, 0x41,
                                   0xb4, 0x01, 0x48, 0x83, 0xc4, 0x38, 0xc3};

// The stub in its own executable page, or 0.
auto BuildNameStub() noexcept -> uint64_t {
	auto* const page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
	if (page == nullptr) {
		return 0;
	}
	const auto gate = reinterpret_cast<uint64_t>(&AltNameGate);
	std::memcpy(page, AltNameStub, sizeof(AltNameStub));
	std::memcpy(page + sizeof(AltNameStub), &gate, sizeof(gate));
	DWORD old = 0;
	if (VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old) == 0) {
		VirtualFree(page, 0, MEM_RELEASE);
		return 0;
	}
	FlushInstructionCache(GetCurrentProcess(), page, sizeof(AltNameStub) + sizeof(gate));
	return reinterpret_cast<uint64_t>(page);
}

// The HD item sprite path resolver's one call of the uniques/sets name lookup (93847: 0xc787f, at +14 of this match)
constexpr char ResolverCall[] = "e8 ?? ?? ?? ?? 48 8b d3 48 8b c8 4c 8b f0 e8 ?? ?? ?? ?? 0f 57 c0 4c 8d 0d";
constexpr uint32_t ResolverCallAt = 14;

// The resolver's r12b test (93847: 0xc7903 match, test at 0xc7910) and its r12 reload (0xc795a), each once and each at
// its distance from the call's match, as the stub relies on them: between the call and the test the resolver writes no r12
// (the captured image's 0xc7884-0xc7910 has only calls, whose callees keep it).
auto ResolverMatches(const D2RL::PluginContext* context) noexcept -> bool {
	uint64_t call = 0, test = 0, reload = 0;
	return sigscan::ScanUnique(context->exeBase, ResolverCall, 0, &call) == 1 &&
	       sigscan::ScanUnique(context->exeBase,
	                           "45 84 ff 4c 8b bc 24 20 01 00 00 75 05 45 84 e4 74 0a 48 85 ff 74 05 40 b6 01", 0, &test) == 1 &&
	       sigscan::ScanUnique(context->exeBase, "4c 8b a4 24 70 01 00 00 0f b6 f8 84 c0 74 65 40 84 f6 75 60", 0, &reload) == 1 &&
	       test == call + 0x92 && reload == call + 0xe9;
}

// --- Tooltip --------------------------------------------------------------------------------------------------------
void __cdecl AltTooltip(const D2RL::PluginContext* context, D2RL::SharedEvents::ItemTooltipEvent* event, void*) noexcept {
	namespace it = D2RL::Items;
	if (event == nullptr || event->structSize < D2RL::SharedEvents::ItemTooltipEventRequiredSize || event->text == nullptr ||
	    g_items == nullptr || g_stat < 0) {
		return;
	}
	it::ItemInfo info {.structSize = it::ItemInfoSize};  // the line shows with the alternate art: identified only
	if (g_items->getItemInfo(context, event->item, &info) != it::Result::Success || (info.stateFlags & it::ItemStateIdentified) == 0) {
		return;
	}
	it::ItemDetails details {.structSize = it::ItemDetailsSize};
	if (g_items->getItemDetails(context, event->item, &details, nullptr, 0) != it::Result::Success || details.statCount == 0) {
		return;
	}
	std::array<it::ItemStatValue, 64> local {};
	std::vector<it::ItemStatValue> large;
	it::ItemStatValue* stats = local.data();
	if (details.statCount > local.size()) {
		large.resize(details.statCount);
		stats = large.data();
	}
	const uint32_t capacity = details.statCount > local.size() ? details.statCount : static_cast<uint32_t>(local.size());
	if (g_items->getItemDetails(context, event->item, &details, stats, capacity) != it::Result::Success) {
		return;
	}
	const uint32_t count = details.statCount < capacity ? details.statCount : capacity;
	for (uint32_t i = 0; i < count; ++i) {
		if (stats[i].statId == static_cast<uint32_t>(g_stat) && stats[i].value == AnniversaryValue) {
			constexpr uint32_t size = sizeof(TooltipLine) - 1;
			if (size < event->capacity) {
				std::memcpy(event->text, TooltipLine, size + 1);
				event->length = size;
			}
			return;
		}
	}
}

// --- Install --------------------------------------------------------------------------------------------------------
// The row of each name in a mod table's `column`, numbered as D2R does (by row, "Expansion" rows skipped), or empty.
auto RowsByName(const D2RL::PluginContext* context, const char* table, std::string_view column)
    -> std::map<std::string, int32_t, std::less<>> {
	namespace lines = pd2::corruption_lines;
	std::map<std::string, int32_t, std::less<>> rows;
	std::string text;
	if (!propids::ReadExcel(context, table, &text)) {
		return rows;
	}
	const lines::Table parsed = lines::ParseTable(text);
	const int at = parsed.Column(column);
	if (at < 0) {
		return rows;
	}
	int32_t ordinal = 0;
	for (const auto& row : parsed.rows) {
		const std::string_view name = lines::Table::Cell(row, at);
		if (name == "Expansion") {
			continue;
		}
		rows.emplace(std::string(name), ordinal++);  // the first row of a repeated name, as D2R's own lookups
	}
	return rows;
}

auto ResolveRows(const D2RL::PluginContext* context) noexcept -> void {
	const auto uniques = RowsByName(context, "uniqueitems.txt", "index");
	const auto stats = RowsByName(context, "itemstatcost.txt", "Stat");
	if (uniques.empty()) {
		plog::Warn("alt skins: uniqueitems.txt unreadable, using the built-in rows");
	}
	for (size_t i = 0; i < SkinCount; ++i) {
		const auto found = uniques.find(std::string_view(Skins[i].row));
		g_rows[i] = uniques.empty() ? Skins[i].id : found != uniques.end() ? found->second : -1;
		if (g_rows[i] != Skins[i].id) {
			plog::Warn("alt skins: %s is row %d, not %d", Skins[i].row, g_rows[i], Skins[i].id);
		}
	}
	const auto stat = stats.find(std::string_view("item_shiny_appearance"));
	g_stat = stat != stats.end() ? stat->second : stats.empty() ? 396 : -1;
	g_property = propids::Resolve("shiny-appearance");
}

void InstallAltSkins(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	ResolveRows(context);
	const bool data = g_stat >= 0 && g_property >= 0;
	// TreasureClassDropCore's one call of DropItemAt (93847: 0x4410c7, `E8 rel32` at +23 of this match)
	const bool roll = data &&
	                  RedirectCall(context, "48 8b 54 24 58 45 8b ce 45 8b c7 90 49 8b cc 89 74 24 28 89 7c 24 20 e8", 23,
	                               reinterpret_cast<uint64_t>(&AltDrop), reinterpret_cast<uint64_t*>(&g_dropOriginal));
	rule(roll, "alt skin roll", data ? " FAILED (signature, bytes or relay)" : " FAILED (no shiny-appearance row)");
	// Only with dye_tint's draw hooks in (order 210, before this): without them the alternate would draw with the unique's tint.
	const bool tint = DyeDrawHooked();
	const uint64_t stub = tint && g_stat >= 0 && ResolverMatches(context) ? BuildNameStub() : 0;
	const bool sprite = stub != 0 &&
	                    RedirectCall(context, ResolverCall, ResolverCallAt, stub, reinterpret_cast<uint64_t*>(&g_nameOriginal));
	// The stub page stays allocated on failure: RedirectCall keeps its relay, which jumps to the stub, when it cannot confirm the rollback.
	rule(sprite, "alt skin sprite", tint ? " FAILED (signature, bytes, stub or relay)" : " FAILED (dye tint draw hooks not in)");
	g_spriteOn = sprite;
	const D2RL::SharedEventService* events = nullptr;
	bool tooltip = context->QueryService(&g_items) == D2RL::ServiceQueryResult::Success &&
	               D2RL::HasItemServiceField(g_items, D2RL::ItemServiceDetailsFieldEnd) && g_items->getItemDetails != nullptr &&
	               context->QueryService(&events) == D2RL::ServiceQueryResult::Success &&
	               D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceRequiredSize);
	if (tooltip) {
		const D2RL::SharedEvents::ItemTooltipListener listener {
		    .structSize = D2RL::SharedEvents::ItemTooltipListenerSize,
		    .region = D2RL::SharedEvents::ItemTooltipRegion::Attributes,
		    .position = D2RL::SharedEvents::ItemTooltipPosition::Bottom,
		    .callback = AltTooltip,
		};
		D2RL::SharedEvents::ListenerHandle handle = D2RL::SharedEvents::InvalidHandle;
		tooltip = events->registerItemTooltipListener(context, &listener, &handle) == D2RL::SharedEvents::Result::Success;
	}
	if (!tooltip) {
		g_items = nullptr;
	}
	rule(tooltip, "alt skin tooltip", " FAILED (item or shared event service)");
}

}  // namespace

// For dye_tint.cpp's HD item draw: true for an identified item drawn with its alternate skin (no colour transform).
auto itemrules::AltSkinned(Unit* item) noexcept -> bool {
	const auto testFlag = d2r::Engine<int32_t (*)(Unit*, uint32_t) noexcept>(d2r::sig::ItemTestFlag);
	return g_spriteOn && AltSprite(item) != nullptr && testFlag != nullptr && testFlag(item, ItemIdentified) != 0;
}

PD2R_ITEM_RULE(InstallAltSkins, 260)
