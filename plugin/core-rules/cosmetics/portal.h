#pragma once

#include "pd2_engine.h"
#include "player_store.h"

namespace pd2::portal {

// Match town_portal.json. An out-of-range index crashes every client rendering the portal.
constexpr int VariantCount = 4;
constexpr int InvaderVariant = 3;
constexpr int Angelic = persistence::PortalChoice::Angelic;
constexpr int State = 220;  // chronicleportal
constexpr int Stat = 364;   // customization_index

constexpr auto Variant(int choice, int count) noexcept -> int {
	const int index = choice == persistence::PortalChoice::Invader ? InvaderVariant : choice == Angelic ? Angelic : 0;
	return index < count ? index : 0;
}

// The host sets and clears Angelic and Black Invader only. Chronicle gold (index 1) is D2R's own: the client's Chronicle sync asks for it
// (cosmetics/chronicle.h), so the host never grants or keeps it.
constexpr auto Next(int current, int desired) noexcept -> int {
	if (desired == Angelic || desired == InvaderVariant) return desired;
	return current == Angelic || current == InvaderVariant ? 0 : current;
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
	void* list = d2r::Engine<void* (*)(d2r::Unit*, int) noexcept>(UnitStateList)(unit, State);
	const int current = list ? d2r::Engine<int (*)(uint32_t, void*, int, int) noexcept>(ListStatValue)(flag, list, Stat, 0) : 0;
	const int desired = Next(current, Variant(choice, VariantCount));
	if (desired == current) return;
	const auto set = d2r::Engine<void (*)(uint32_t, void*, int, int, int) noexcept>(SetListStat);
	const auto toggle = d2r::Engine<void (*)(d2r::Unit*, int, int) noexcept>(SetStateBit);
	if (!desired) {
		toggle(unit, State, 0);
		d2r::Engine<void (*)(d2r::Unit*, void*) noexcept>(DetachStatList)(unit, list);
		d2r::Engine<void (*)(uint32_t, void*) noexcept>(FreeStatList)(flag, list);
		return;
	}
	if (!list) {
		list = d2r::Engine<void* (*)(int, int, int, int) noexcept>(NewStatList)(
		    0, 0, 0, d2r::At<int>(unit, d2r::rva::UnitIdField));
		if (!list) return;
		d2r::Engine<void (*)(void*, int) noexcept>(SetListState)(list, State);
		d2r::Engine<void (*)(d2r::Unit*, void*, int) noexcept>(AttachStatList)(unit, list, 1);
	}
	set(flag, list, Stat, desired, 0);
	toggle(unit, State, 1);
}

}  // namespace pd2::portal
