#pragma once

#include "pd2_engine.h"
#include "player_store.h"
#include "portal_state.h"

namespace pd2::portal {

// Match town_portal.json. An out-of-range index crashes every client rendering the portal.
constexpr int VariantCount = 5;
constexpr int InvaderVariant = 3;
constexpr int WakeVariant = 4;
// Index 2 is the retired Angelic Portal (#3537): kept in the list so Black Invader stays 3, never set.
constexpr int RetiredVariant = 2;

constexpr auto Variant(int choice, int count) noexcept -> int {
	const int index = choice == persistence::PortalChoice::Invader ? InvaderVariant
	                : choice == persistence::PortalChoice::Wake    ? WakeVariant
	                                                               : 0;
	return index < count ? index : 0;
}

// The host sets and clears Black Invader and Archangel's Wake only, and clears a stale retired index. Chronicle gold
// (index 1) is D2R's own: the client's Chronicle sync asks for it (cosmetics/chronicle.h), so the host never grants
// or keeps it.
constexpr auto Next(int current, int desired) noexcept -> int {
	if (desired == InvaderVariant || desired == WakeVariant) return desired;
	return current == RetiredVariant || current == InvaderVariant || current == WakeVariant ? 0 : current;
}

// The SDK has no state-list service. Use the stock sender's owner state on the host game
// thread (docs/research/cosmetics/portal-vfx-variant.md). Leave existing portal objects alone.
inline void Apply(d2r::Game* game, d2r::Unit* unit, int choice) noexcept {
	using namespace d2r::sig;
	if (choice < 0) return;
	for (const auto* entry : {&UnitStateList, &ListStatValue, &NewStatList, &SetListState, &AttachStatList,
	                          &SetListStat, &SetStateBit, &DetachStatList, &FreeStatList})
		if (entry->state != sigscan::State::Ok) return;
	const auto flag = d2r::DataFlag(game);
	void* list = d2r::Engine<void* (*)(d2r::Unit*, int) noexcept>(d2r::sig::UnitStateList)(unit, State);
	const int current = list ? d2r::Engine<int (*)(uint32_t, void*, int, int) noexcept>(d2r::sig::ListStatValue)(flag, list, Stat, 0) : 0;
	const int desired = Next(current, Variant(choice, VariantCount));
	if (desired == current) return;
	const auto set = d2r::Engine<void (*)(uint32_t, void*, int, int, int) noexcept>(d2r::sig::SetListStat);
	const auto toggle = d2r::Engine<void (*)(d2r::Unit*, int, int) noexcept>(d2r::sig::SetStateBit);
	if (!desired) {
		toggle(unit, State, 0);
		d2r::Engine<void (*)(d2r::Unit*, void*) noexcept>(d2r::sig::DetachStatList)(unit, list);
		d2r::Engine<void (*)(uint32_t, void*) noexcept>(d2r::sig::FreeStatList)(flag, list);
		return;
	}
	if (!list) {
		list = d2r::Engine<void* (*)(int, int, int, int) noexcept>(d2r::sig::NewStatList)(
		    0, 0, 0, d2r::At<int>(unit, d2r::rva::UnitIdField));
		if (!list) return;
		d2r::Engine<void (*)(void*, int) noexcept>(d2r::sig::SetListState)(list, State);
		d2r::Engine<void (*)(d2r::Unit*, void*, int) noexcept>(d2r::sig::AttachStatList)(unit, list, 1);
	}
	set(flag, list, Stat, desired, 0);
	toggle(unit, State, 1);
}

}  // namespace pd2::portal
