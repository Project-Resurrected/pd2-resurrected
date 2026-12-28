// PD2's per-hand stat sum and the unlimited books' item spell entries.
// Moved verbatim from item_rules.cpp (#2198).
#include "shared.h"

#include "hand_layers.h"


// PD2's 0x10381720: each item-type layer of the stat that the wielded weapon is of; the 1han and 2han layers also look at
// the other hand (common/hand_layers.h).
auto HandStatSum(Unit* unit, uint32_t stat) noexcept -> int32_t {
	using namespace d2r::rva;
	Unit* weapon = unit != nullptr ? d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::UnitWeapon)(unit) : nullptr;
	const uint8_t* tables = weapon != nullptr ? ::DataTables(d2r::api.unitDataFlag(unit)) : nullptr;
	if (tables == nullptr) {
		return 0;
	}
	void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(unit, __FILE__, __LINE__);
	const auto bodyItem = d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::InventoryBodyItem);
	Unit* right = inventory != nullptr ? bodyItem(inventory, 4) : nullptr;  // bodylocs 4 and 5 are the hands
	Unit* other = right == weapon && inventory != nullptr ? bodyItem(inventory, 5) : right;
	const auto isType = d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType);
	const int64_t types = At<int64_t>(tables, TablesItemTypesCount);
	const pd2::hand_layers::Hands hands {
	    .other = other == nullptr ? pd2::hand_layers::Other::Empty : other == weapon ? pd2::hand_layers::Other::Same : pd2::hand_layers::Other::Another,
	    .twoHanded = isType(weapon, ItemType2han) != 0,
	    .dualWields = d2r::sig::DualWieldClass.state == sigscan::State::Ok &&
	                  d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::DualWieldClass)(unit) != 0};
	int32_t sum = 0;
	for (int32_t type = 1; type < types; ++type) {
		const auto layer = type == ItemType2han   ? pd2::hand_layers::Layer::TwoHand
		                   : type == ItemType1han ? pd2::hand_layers::Layer::OneHand
		                                          : pd2::hand_layers::Layer::Other;
		if (pd2::hand_layers::Counts(layer, isType(weapon, type) != 0, hands)) {
			sum += StatOf(unit, static_cast<int32_t>(stat), type);
		}
	}
	return sum;
}

// The unlimited books' item spell entries (17 and 18), written through the SDK's MutationService (no service adds an
// item spell); the patch is refused unless both entries are still empty.
auto PatchUnlimitedBooks(const D2RL::PluginContext* context) noexcept -> bool {
	using namespace d2r::rva;
	const D2RL::MutationService* mutations = nullptr;
	D2RL::Mutations::TransactionHandle transaction = 0;
	if (context->QueryService(&mutations) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceRequiredSize) ||
	    mutations->beginTransaction(context, &transaction) != D2RL::Mutations::Result::Success) {
		return false;
	}
	static constexpr uint8_t Empty[2 * ItemSpellEntrySize] = {};
	static constexpr int32_t Books[2 * 3] = {UnlimitedPortalCheck, UnlimitedPortalUse, 1, 0, AlmanacUseSlot, 1};
	static_assert(sizeof(Books) == sizeof(Empty));
	const D2RL::Mutations::BytePatchRequest patch{
		.structSize = D2RL::Mutations::BytePatchRequestSize,
		.rva = d2r::sig::ItemSpellTable.rva + static_cast<uint64_t>(UnlimitedPortalSpell) * ItemSpellEntrySize,
		.expected = Empty,
		.expectedSize = sizeof(Empty),
		.bytes = Books,
		.size = sizeof(Books)};
	D2RL::Mutations::OperationHandle operation = 0;
	D2RL::Mutations::CommitResult result{.structSize = D2RL::Mutations::CommitResultSize};
	if (mutations->stageBytePatch(context, transaction, &patch, &operation) != D2RL::Mutations::Result::Success ||
	    mutations->commit(context, transaction, &result) != D2RL::Mutations::Result::Success) {
		mutations->cancelTransaction(context, transaction);
		return false;
	}
	return true;
}

// Item rules (item/registry.h): the order numbers keep InstallItemRules' earlier call order.
static void InstallItemBooks(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	// Unlimited books (IR5): D2R's item spell table is data; its free entry 17 gets the Town Portal handlers and 18
	// none (core-events' hooks identify all), both with keep 1, so the book stays after its use
	const bool unlimited = PatchUnlimitedBooks(context);
	rule(unlimited, "unlimited books", " FAILED (entries not empty, or no mutation service)");
}
PD2R_ITEM_RULE(InstallItemBooks, 100)
