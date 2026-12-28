// The SDK discards queued game work when a game ends (#3824). A hotkey or a stack split still queued then must not keep the
// next games from queueing theirs. The real installs register the listeners; no game.
#define _CRT_SECURE_NO_WARNINGS
#define g_part g_hotkeysPart
#include "../core-ui/hotkeys.cpp"
#undef g_part
#include "../core-ui/stack_split.cpp"

#include <cstdio>

// The other parts these two files call; none of them queues a job
namespace stash_affinity {
auto ViewPage() noexcept -> uint32_t { return 0; }
auto WantedBase() noexcept -> uint32_t { return 0; }
auto StackCount(D2RL::ItemHandle) noexcept -> int32_t { return 1; }
auto CutToCube(D2RL::PlayerHandle, const D2RL::Items::ItemInfo&, int32_t, int32_t) noexcept -> D2RL::Items::Result { return D2RL::Items::Result::Conflict; }
auto SendGuestDeposit(uint32_t, uint32_t, int32_t, int32_t) noexcept -> bool { return false; }
}
auto inventory_lock::IsLocked() noexcept -> bool { return false; }
auto inventory_lock::Holds(void*, int32_t) noexcept -> bool { return false; }
auto inventory_lock::HoldsHostItem(uint32_t, int32_t) noexcept -> bool { return false; }
auto inventory_lock::GuestMoveAllowed(D2RL::PlayerHandle, uint32_t, int32_t) noexcept -> bool { return true; }
uint64_t stash_tabs::OrdinaryView(bool, uint32_t) noexcept { return 0; }
bool guest_stash::Resolve(uint64_t) noexcept { return false; }
void guest_stash::TryMove(void*, uint64_t, void*, Container) noexcept {}
bool guest_stash::StartWithdrawal(void*, uint64_t, void*, Container, bool) noexcept { return false; }
bool guest_stash::Selected(Container, uint32_t&) noexcept { return false; }
bool controller_split::ModifierHeld() noexcept { return true; }  // Ctrl for a split
namespace hotkeys::guest_identify {
bool Install(const D2RL::PluginContext*) noexcept { return false; }
std::optional<Decision> Activate(const D2RL::PluginContext*, const D2RL::ThreadService*, const D2RL::InventoryService*, const ItemInteractionEvent&,
                                 const items::ItemInfo&) noexcept {
	return {};
}
}
namespace hotkeys::binds {
bool Install(const D2RL::PluginContext*, const D2RL::ThreadService*) noexcept { return false; }
ConnectionId CurrentGuest() noexcept { return {}; }
bool Send(const items::ItemInfo&) noexcept { return false; }
bool Send(const items::ItemInfo&, ConnectionId) noexcept { return false; }
}

namespace {

using namespace D2RL;
using C = Items::ItemContainer;
namespace life = Lifecycle;

std::vector<life::GameplayEventListener> listeners;
std::vector<Threads::Callback> jobs;  // the game thread's queue; empty() is also what a session change does to it
bool holding = false;
int failures = 0;

void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	failures += ok ? 0 : 1;
}

void Send(life::GameplayEventKind kind) {
	const life::GameplayEvent event {.structSize = life::GameplayEventSize, .kind = kind, .playerId = 1};
	for (const auto& listener : listeners) {
		if (listener.kind == kind) listener.callback(nullptr, &event, nullptr);
	}
}

// Save and Exit with work still queued, then the next game
void NextGame() {
	jobs.clear();
	Send(life::GameplayEventKind::GameLeft);
	Send(life::GameplayEventKind::GameJoined);
	Send(life::GameplayEventKind::LocalPlayerReady);
	jobs.clear();
}

// The stash hotkey on an inventory item: true when a job is queued for it
auto Hotkey() -> bool {
	const auto before = jobs.size();
	const Items::ItemInfo item {.code = 42, .runtimeId = 7, .container = C::Inventory, .quantity = 1};
	hotkeys::Queue(hotkeys::Act::Stash, 21, item, 0);
	return jobs.size() == before + 1;
}

// A held stack put down with Ctrl: true when its split is queued (picking it up queues a note of the stored stacks)
auto Split() -> bool {
	holding = true;
	stack_split::Watch(nullptr, nullptr);
	const auto before = jobs.size();
	holding = false;
	stack_split::Watch(nullptr, nullptr);
	return jobs.size() == before + 1 && jobs.back() == stack_split::SplitNow;
}

}  // namespace

int main() {
	InventoryService inventory {.serviceSize = InventoryServiceSize, .serviceVersion = InventoryService::AbiVersion};
	inventory.getLocalPlayer = [](const PluginContext*, PlayerHandle* out) noexcept { *out = 21; return Inventory::Result::Success; };
	inventory.getCursorItem = [](const PluginContext*, PlayerHandle, ItemHandle* out) noexcept {
		*out = holding ? 9 : InvalidItemHandle;
		return holding ? Inventory::Result::Success : Inventory::Result::NotFound;
	};
	inventory.forEachInventoryItem = [](const PluginContext*, PlayerHandle, const Inventory::ItemFilter*, Inventory::ItemCallback, void*) noexcept {
		return Inventory::Result::Success;
	};
	ItemService itemService {.serviceSize = ItemServiceSize, .serviceVersion = ItemService::AbiVersion};
	itemService.getItemInfo = [](const PluginContext*, ItemHandle, Items::ItemInfo* out) noexcept {
		*out = {.structSize = Items::ItemInfoSize, .handle = 9, .code = Items::MakeItemCode("r01"), .runtimeId = 9, .quantity = 5};
		return Items::Result::Success;
	};
	ThreadService threads {.serviceSize = ThreadServiceSize, .serviceVersion = ThreadService::AbiVersion};
	threads.runOnGameThread = [](const PluginContext*, Threads::Callback fn, void*) noexcept { jobs.push_back(fn); return Threads::Result::Success; };
	threads.runOnUiThread = [](const PluginContext*, Threads::Callback, void*) noexcept { return Threads::Result::Success; };
	LifecycleService lifecycle {.serviceSize = LifecycleServiceSize, .serviceVersion = LifecycleService::AbiVersion};
	lifecycle.registerGameplayEventListener = [](const PluginContext*, const life::GameplayEventListener* listener, life::ListenerHandle*) noexcept {
		listeners.push_back(*listener);
		return life::Result::Success;
	};
	ItemInteractionService interactions {.serviceSize = ItemInteractionServiceSize, .serviceVersion = ItemInteractionService::AbiVersion};
	interactions.registerListener = [](const PluginContext*, const ItemInteractions::ItemInteractionListener*, ItemInteractions::ListenerHandle*) noexcept {
		return ItemInteractions::Result::Success;
	};
	static const void* services[] = {&inventory, &itemService, &threads, &lifecycle, &interactions};
	PluginApi api {.apiSize = PluginApiSize};
	api.queryService = [](const PluginContext*, ServiceId id, uint32_t, const void** out) noexcept {
		constexpr ServiceId ids[] = {InventoryService::Id, ItemService::Id, ThreadService::Id, LifecycleService::Id, ItemInteractionService::Id};
		for (size_t i = 0; i < std::size(ids); ++i) {
			if (ids[i] == id) {
				*out = services[i];
				return ServiceQueryResult::Success;
			}
		}
		return ServiceQueryResult::Unavailable;
	};
	const PluginContext context {.contextSize = PluginContextSize, .api = &api, .exeBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))};
	d2r::sig::ItemIsType.address = reinterpret_cast<uint64_t>(+[](d2r::Unit*, int32_t) noexcept -> int32_t { return 0; });
	d2r::sig::ClientFindUnit.address = reinterpret_cast<uint64_t>(+[](uint32_t, int32_t) noexcept -> d2r::Unit* { return nullptr; });
	d2r::sig::ItemIsType.state = d2r::sig::ClientFindUnit.state = sigscan::State::Ok;
	char report[256] = "";
	hotkeys::Install(&context, report, sizeof(report));
	Check(std::strncmp(report, "FAILED", 6) != 0, "the hotkeys install");
	stack_split::Install(&context, report, sizeof(report));
	Check(std::strncmp(report, "FAILED", 6) != 0, "the split installs");

	Send(life::GameplayEventKind::LocalPlayerReady);
	Check(Hotkey() && !Hotkey(), "a hotkey queues one job at a time");
	NextGame();
	Check(Hotkey(), "a hotkey works in the game after one that ended with a job queued");
	Check(Split() && !Split(), "a split queues one job at a time");
	NextGame();
	Check(Split(), "a split works in the game after one that ended with a split queued");
	std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
