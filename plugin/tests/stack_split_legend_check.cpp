// The pad's "LB + A Split Stack" legend (#3823): shown only for a held stack the chord splits, with SDK service doubles.
#include "../core-ui/stack_split.cpp"

#include <cstdio>
#include <cstring>

bool controller_split::ModifierHeld() noexcept { return false; }

namespace {

using namespace D2RL;
Items::ItemInfo held {};
Threads::Result gameThread = Threads::Result::Success;
int32_t type = 0;  // the held item's itemtypes row
bool shown[2] {};
int failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	failures += ok ? 0 : 1;
}

// A game begins with the stack on the cursor; true when both legend widgets show
auto Legend(uint32_t code, int32_t quantity, int32_t itemType) -> bool {
	held = {.structSize = Items::ItemInfoSize, .handle = 7, .code = code, .runtimeId = 7, .container = Items::ItemContainer::Cursor};
	held.quantity = quantity;
	type = itemType;
	stack_split::g_watching = false;
	stack_split::StartWatch(nullptr, nullptr, nullptr);
	Check(shown[0] == shown[1], "both parts of the legend agree");
	return shown[0];
}

template <class Fn>
void Bind(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

}  // namespace

int main() {
	Bind(d2r::sig::ClientFindUnit, +[](uint32_t id, int32_t kind) noexcept -> d2r::Unit* {
		return id == held.runtimeId && kind == 4 ? reinterpret_cast<d2r::Unit*>(&held) : nullptr;
	});
	Bind(d2r::sig::ItemIsType, +[](d2r::Unit*, int32_t asked) noexcept -> int32_t { return asked == type; });
	InventoryService inventory {};
	inventory.getLocalPlayer = [](const PluginContext*, PlayerHandle* player) noexcept {
		*player = 1;
		return Inventory::Result::Success;
	};
	inventory.getCursorItem = [](const PluginContext*, PlayerHandle, ItemHandle* item) noexcept {
		*item = held.handle;
		return Inventory::Result::Success;
	};
	inventory.forEachInventoryItem = [](const PluginContext*, PlayerHandle, const Inventory::ItemFilter*, Inventory::ItemCallback, void*) noexcept {
		return Inventory::Result::Success;
	};
	ItemService items {};
	items.getItemInfo = [](const PluginContext*, ItemHandle, Items::ItemInfo* info) noexcept {
		*info = held;
		return Items::Result::Success;
	};
	ThreadService threads {};
	threads.runOnGameThread = [](const PluginContext*, Threads::Callback, void*) noexcept { return gameThread; };
	threads.runOnUiThread = [](const PluginContext*, Threads::Callback, void*) noexcept { return Threads::Result::Success; };
	WidgetService widgets {};
	widgets.findPanel = [](const PluginContext*, const char*, Widgets::WidgetHandle* panel) noexcept {
		*panel = 1;
		return Widgets::Result::Success;
	};
	widgets.findWidget = [](const PluginContext*, Widgets::WidgetHandle, const char* name, Widgets::WidgetHandle* widget) noexcept {
		*widget = std::strcmp(name, "pd2rSplitLegend") == 0 ? 3 : 2;
		return Widgets::Result::Success;
	};
	widgets.setWidgetVisible = [](const PluginContext*, Widgets::WidgetHandle widget, bool visible) noexcept {
		shown[widget - 2] = visible;
		return Widgets::Result::Success;
	};
	stack_split::g_inventory = &inventory;
	stack_split::g_items = &items;
	stack_split::g_threads = &threads;
	stack_split::g_widgets = &widgets;

	constexpr int32_t Rune = 74;
	Check(Legend(Items::MakeItemCode("r01"), 5, Rune), "a stack of runes shows it");
	Check(!Legend(Items::MakeItemCode("r01"), 1, Rune), "one rune does not");
	Check(!Legend(Items::MakeItemCode("tbk"), 20, 18), "nor a tome");
	Check(!Legend(Items::MakeItemCode("aqv"), 350, stack_split::TypeMissile), "nor arrows, which never split");
	Check(!Legend(Items::MakeItemCode("jav"), 60, stack_split::TypeThrown), "nor javelins");
	Check(Legend(Items::MakeItemCode("r01"), 5, Rune), "runes show it again");
	gameThread = Threads::Result::Unavailable;  // a TCP/IP guest
	Check(!Legend(Items::MakeItemCode("r01"), 5, Rune), "a guest, who gets no pad split, sees none");
	std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
