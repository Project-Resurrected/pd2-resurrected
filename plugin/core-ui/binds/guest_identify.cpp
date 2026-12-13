#include "guest_identify.h"
#include "pd2_engine.h"
#include <D2RLPlugin/context.h>

namespace hotkeys::guest_identify {
namespace {
using d2r::Unit;
namespace inv = D2RL::Inventory;

// The SDK supplies the grid event and inventory snapshot, but has no guest use-item action.
// Call the same UI routine as right click. Both getters come from the grid's mode-5 branch.
struct Native {
	void (*use)(Unit*, uint32_t) noexcept;
	int (*mode)() noexcept;
	Unit* (*active)() noexcept;

	Unit* resolve(const Source& source) const noexcept {
		if (!source.code) return nullptr;
		auto* unit = d2r::Engine<Unit* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ClientFindUnit)(source.id, 4);
		if (!unit || d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::ItemCode)(unit) != source.code ||
		    d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage)(unit) != 0) return nullptr;
		if (source.code == Tome &&
		    d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(unit, d2r::rva::StatQuantity, 0) != source.quantity)
			return nullptr;
		return unit;
	}
};
Native native {};

inv::IterationAction Visit(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept {
	auto& source = *static_cast<Source*>(user);
	source.Consider(*item);
	return source.code == Almanac ? inv::IterationAction::Stop : inv::IterationAction::Continue;
}
}  // namespace

bool Install(const D2RL::PluginContext* context) noexcept {
	using sigscan::Entry;
	using sigscan::Kind;
	constexpr auto grid = "e8 ?? ?? ?? ?? 83 f8 05 0f 85 ?? ?? ?? ?? e8 ?? ?? ?? ?? 48 8b 0e 48 8d 54 24 70 4c 8b f0";
	Entry use {"InventoryUse", "hotkeys", Kind::Code, 0, 0,
	           "40 55 53 57 41 54 41 57 48 8d 6c 24 e0 48 81 ec 20 01 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 45 10 8b da 4c 8b f9"};
	Entry mode {"GridMode", "hotkeys", Kind::Rip, 1, 5, grid};
	Entry active {"GridSource", "hotkeys", Kind::Rip, 15, 19, grid};
	mode.expectedBytes = "8b 05 ?? ?? ?? ?? c3";
	active.expectedBytes = "48 8b 05 ?? ?? ?? ?? c3";
	Entry* sites[] = {&use, &mode, &active};
	sigscan::Resolve(sites, 3, context->exeBase, nullptr, 0);
	for (auto* site : {&use, &mode, &active, &d2r::sig::ClientFindUnit, &d2r::sig::ItemCode, &d2r::sig::ItemPage, &d2r::sig::UnitStat})
		if (site->state != sigscan::State::Ok) return false;
	native = {d2r::Engine<decltype(native.use)>(use), d2r::Engine<decltype(native.mode)>(mode), d2r::Engine<decltype(native.active)>(active)};
	return true;
}

std::optional<Decision> Activate(const D2RL::PluginContext* ctx, const D2RL::ThreadService* threads, const D2RL::InventoryService* inventory,
                                 const ItemInteractionEvent& event, const items::ItemInfo& target) noexcept {
	if (!native.use || !Eligible(event, target)) return std::nullopt;
	// Only Unavailable means a joined client. Busy and other errors keep the local path.
	if (threads->runOnGameThread(ctx, [](const D2RL::PluginContext*, void*) noexcept {}, nullptr) != D2RL::Threads::Result::Unavailable)
		return std::nullopt;
	D2RL::ItemHandle cursor {};
	const auto cursorResult = inventory->getCursorItem(ctx, event.player, &cursor);
	if (auto decision = CursorDecision(cursorResult, cursor)) return *decision;
	const inv::ItemFilter filter {.structSize = inv::ItemFilterSize, .containerMask = items::ContainerBit(items::ItemContainer::Inventory)};
	Source source {};
	source.targeted = target.container != items::ItemContainer::Inventory && target.container != items::ItemContainer::Cube;
	if (inventory->forEachInventoryItem(ctx, event.player, &filter, Visit, &source) != inv::Result::Success) return Decision::Consume;
	return Use(source, native);
}
}  // namespace hotkeys::guest_identify
