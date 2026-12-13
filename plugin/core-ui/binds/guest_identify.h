#pragma once

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/threads.h>
#include <optional>

namespace hotkeys::guest_identify {
namespace items = D2RL::Items;
using D2RL::ItemInteractions::Decision;
using D2RL::ItemInteractions::ItemInteractionEvent;

constexpr auto Almanac = items::MakeItemCode("rid");
constexpr auto Tome = items::MakeItemCode("ibk");
constexpr auto Scroll = items::MakeItemCode("isc");

struct Source {
	uint32_t code {}, id {};
	int32_t quantity {};
	bool targeted = false;  // a stash target: the Almanac's host sweep never reaches it

	void Consider(const items::ItemInfo& item) noexcept {
		if (item.container != items::ItemContainer::Inventory || item.quantity < 1 || code == Almanac ||
		    (targeted && item.code == Almanac)) return;
		if (item.code == Almanac || (item.code == Tome && item.quantity >= 2 && code != Tome) ||
		    (item.code == Scroll && !code)) {
			*this = {item.code, item.runtimeId, item.quantity, targeted};
		}
	}
};

constexpr bool Eligible(const ItemInteractionEvent& event, const items::ItemInfo& target) noexcept {
	using C = items::ItemContainer;
	return event.container == target.container &&
	       // Shared pages stay out: on LAN the guest's native target click left a Shared ring unidentified (#2130)
	       (target.container == C::Inventory || target.container == C::Cube || target.container == C::PersonalStash) &&
	       !(target.stateFlags & items::ItemStateIdentified);
}

// NotFound is the SDK's empty cursor. Only a confirmed held item belongs to
// the native cursor path. A failed lookup must not fall through to Shift+equip.
constexpr std::optional<Decision> CursorDecision(D2RL::Inventory::Result result, D2RL::ItemHandle held) noexcept {
	if (result == D2RL::Inventory::Result::NotFound && held == D2RL::InvalidItemHandle) return std::nullopt;
	if (result == D2RL::Inventory::Result::Success && held != D2RL::InvalidItemHandle) return Decision::Continue;
	return Decision::Consume;
}

// Only the exact source armed by this click can pass the original click on to the grid.
// A failed use must never become Shift+equip.
template<class Native>
Decision Use(const Source& source, Native& native) noexcept {
	// The mouse hand idles from 0 into 1. Movement reverses that animation
	// through 2 back to 0. Mode 3 can carry an item, and 5/6 are targeting.
	const int mode = native.mode();
	if ((mode != 0 && mode != 1 && mode != 2) || native.active()) return Decision::Continue;
	auto* unit = native.resolve(source);
	if (!unit) return Decision::Consume;
	// Inventory use gates on bit (keep + 1). Spell 18 keeps the Almanac and has no target.
	native.use(unit, source.code == Almanac ? 2 : 1);
	if (source.code == Almanac) return Decision::Consume;
	return native.mode() == 5 && native.active() == unit ? Decision::Continue : Decision::Consume;
}

bool Install(const D2RL::PluginContext* context) noexcept;
std::optional<Decision> Activate(const D2RL::PluginContext*, const D2RL::ThreadService*, const D2RL::InventoryService*,
                                 const ItemInteractionEvent&, const items::ItemInfo&) noexcept;
}  // namespace hotkeys::guest_identify
