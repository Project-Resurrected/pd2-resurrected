// PD2's item rules for Ormus' Robes (docs/research/items/p12-ormus-robes.md):
//
// - properties func 25 (`sorc-skill-rand-ctc`, ProjectDiablo.dll 0x103a12a0) in D2R's free property slot 26: one
//   random skill of PD2's sorceress list gets +param, and the item casts that skill on cast (item_skilloncast) at
//   chance min and level max, both adjusted by the skill as PD2 does.
//   The Cast Triggers companion fires item_skilloncast (IR2, the stat's event in itemstatcost.txt).
// - curses (docs/research/items/ir4-curses.md): max curses (a target holds up to the caster's max_curses + 1 curses) and
//   curse resistance (curse_effectiveness on the target scales the curse's stats), around D2R's ApplyCurse; PD2's
//   gate (#264): resisted-to-0 cancels, stat 109 cuts the duration (cap 75 on a player), attract no longer refuses.
//   Dark Pact (#265) consumes a curse and explodes around the target, scaled by the curses it held.
// - skill while equipped and phasing (docs/research/items/ir7-equipped-items.md): item_skillonequip runs its skill as an
//   item aura (D2R's item_aura case and tick, fed stat 375), and Phasing SelfAura drops the unit collision bits.
// - critical and deadly strike (IR3, docs/research/items/ir3-combat-stats.md): PD2's roll and multipliers in place of
//   D2R's, in WeaponDamage's roll block (a byte patch calling WeaponStrike) and D2R's missile roll.
// - op bases, life steal cap and crushing blow (IR3): equipped_eth / missing_hp kept as base stats from the stat
//   callback, lifedrain_percentcap on D2R's add-life, PD2's blow amount in the loader's crushing blow event, and its roll on
//   HitEvents' event 5/6 calls, where PD2's open wounds and deep wounds (event 15) run too.
// - dual wield attack rate (#1867): a player's two weapons attack at the faster one's rate, in D2R's unit rate setter.
#include "item/shared.h"
#include "entry_uses.h"
#include "part_registry.h"

static int g_itemTotal = 0;

auto InstallItemRules(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	g_context = context;
	pd2r::ItemReport rule {report, reportSize};  // every rule: ItemRuleCount() reports the total
	if (reportSize > 0) {
		report[0] = 0;
	}
	if (context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize)) {
		g_threads = nullptr;  // the server stats still work; only the client's tooltips miss them
	}
	if (context->QueryService(&g_tables) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceRequiredSize)) {
		g_tables = nullptr;  // InBank then refuses: no op bases at all rather than a save that fails
		plog::Warn("op bases: no data table service, equipped_eth and missing_hp are off");
	}
	// Every item rule is an entry of item/registry.h, run sorted by (order, name) after the setup above.
	std::vector<pd2r::ItemRuleEntry>& rules = pd2r::ItemRules();  // sorted in place: this runs once
	std::sort(rules.begin(), rules.end(), [](const pd2r::ItemRuleEntry& x, const pd2r::ItemRuleEntry& y) {
		return x.order != y.order ? x.order < y.order : std::strcmp(x.name, y.name) < 0;
	});
	for (const pd2r::ItemRuleEntry& entry : rules) {
		char why[160] = " ";
		if (pd2r::EntriesOk("item", entry.name, why + 1, sizeof(why) - 1)) {
			entry.install(context, rule);
		} else {
			rule(false, entry.name, why);
		}
	}
	// No gem list free (#2279) on loader 1.4: its InventoryRemove tail frees a gem or rune's magic lists itself (#2689).
	g_itemTotal = rule.total;
	return rule.installed;
}

auto ItemRuleCount() noexcept -> int {
	return g_itemTotal;  // set by InstallItemRules, which every caller runs first
}

auto ItemRuleCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size,
	              "ormus rolls %u, strike rolls %u, crits %u, "
	              "deadly strikes %u, equipped_eth changes %u, life steal cap checks %u (blocked %u), crushing blow rolls %u, "
	              "crushing blows %u, curses %u, resisted %u, gated %u, skill on equip changes %u, ticks %u, phasing %u, "
	              "charges replenished %u, map stacks refused %u, T1-T3 maps made normal/superior/magic/rare %u/%u/%u/%u",
	              g_rolls.load(), g_strikeRolls.load(), g_crits.load(), g_deadlyStrikes.load(), g_ethReads.load(),
	              g_capChecks.load(), g_capBlocks.load(), g_blowRolls.load(), g_blows.load(),
	              g_curses.load(), g_curseResisted.load(), g_curseGate.load(), g_equipCallbacks.load(), g_equipTicks.load(), g_phasing.load(),
	              g_chargesReplenished.load(), g_mapStackRefused.load(), g_mapMade[2].load(), g_mapMade[3].load(),
	              g_mapMade[4].load(), g_mapMade[6].load());
}

namespace {

parts::PartReg g_part(40, "items", parts::Counted<InstallItemRules, ItemRuleCount, 600>);
parts::CountersReg g_counters(20, ItemRuleCounters);

}  // namespace
