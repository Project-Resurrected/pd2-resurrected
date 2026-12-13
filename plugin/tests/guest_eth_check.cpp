#include "item/guest_eth.h"
#include <initializer_list>

using namespace pd2::guesteth;

namespace {
bool cap = false, failed = false;

inv::Result Enumerate(const D2RL::PluginContext* context, D2RL::PlayerHandle player, const inv::ItemFilter* filter,
                      inv::ItemCallback visit, void* data) noexcept {
	if (player != 107 || filter->containerMask != items::ContainerBit(items::ItemContainer::Equipment))
		return inv::Result::InvalidArgument;
	items::ItemInfo item {.structSize = items::ItemInfoSize, .container = items::ItemContainer::Equipment};
	item.bodyLocation = 3;  // Purgatory
	visit(context, &item, data);
	item.stateFlags = items::ItemStateIdentified | items::ItemStateEthereal;
	for (int slot : {11, 12, 0, 1}) {
		if (slot == 1 && !cap) continue;
		item.bodyLocation = slot;
		visit(context, &item, data);
	}
	item.container = items::ItemContainer::Inventory;
	item.bodyLocation = 1;
	visit(context, &item, data);
	return failed ? inv::Result::Busy : inv::Result::Success;
}
}

int main() {
	Session session;
	session.Reset(false);
	if (session.Active(session.generation)) return 1;
	session.Reset(true);
	const auto ticket = session.generation;
	if (!session.Active(ticket) || !session.Due(10) || session.Due(109) || !session.Due(110)) return 2;
	D2RL::InventoryService inventory {};
	inventory.getLocalPlayer = [](const D2RL::PluginContext*, D2RL::PlayerHandle* player) noexcept {
		*player = 107;
		return inv::Result::Success;
	};
	inventory.forEachInventoryItem = Enumerate;
	if (Read(nullptr, inventory) != 0) return 3;
	cap = true;
	if (Read(nullptr, inventory) != 1) return 4;
	failed = true;
	if (Read(nullptr, inventory) != -1) return 5;
	failed = false;
	session.Reset(false);
	if (session.Active(ticket)) return 6;
	session.Reset(true);
	if (session.Active(ticket) || !session.Due(111) || Read(nullptr, inventory) != 1) return 7;
	cap = false;
	if (Read(nullptr, inventory) != 0) return 8;
	return 0;
}
