// The stash affinity watch and the stash tabs' open state, with SDK service doubles (#2620): a quick-moved withdrawal
// survives a failed stash read, and a closed stash defers it until the stash shows the tab again.
#include "../core-ui/stash_tabs.cpp"
#include "../core-ui/stash_affinity.cpp"
#include "../core-ui/stash_affinity_parts/watch.cpp"

#include <cstdio>

namespace inventory_lock {
auto GuestMoveAllowed(D2RL::PlayerHandle, uint32_t, int32_t) noexcept -> bool { return false; }
}

namespace {

using D2RL::Inventory::IterationAction;
using InvResult = D2RL::Inventory::Result;
namespace items = D2RL::Items;

constexpr D2RL::PlayerHandle Player = 1;
constexpr uint32_t BigId = 7;
const uint32_t BigCode = pd2::affinity::Code("imma");  // stacks to 255, past WithdrawMax

bool g_hasBig = false;   // the inventory holds the stack of 100
bool g_readFails = false;  // the next stash read fails
uint32_t g_withdrawn = 0;
int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

InvResult LocalPlayer(const D2RL::PluginContext*, D2RL::PlayerHandle* player) noexcept {
	*player = Player;
	return InvResult::Success;
}

InvResult ForEach(const D2RL::PluginContext* context, D2RL::PlayerHandle, const D2RL::Inventory::ItemFilter* filter,
                  D2RL::Inventory::ItemCallback callback, void* user) noexcept {
	if (filter->containerMask != stash_affinity::detail::InventoryOnly.containerMask) {
		return std::exchange(g_readFails, false) ? InvResult::Unavailable : InvResult::Success;
	}
	if (g_hasBig) {
		const items::ItemInfo item {.structSize = items::ItemInfoSize, .handle = BigId, .code = BigCode, .runtimeId = BigId};
		callback(context, &item, user);
	}
	return InvResult::Success;
}

D2RL::Threads::Result Queue(const D2RL::PluginContext*, D2RL::Threads::Callback, void*) noexcept {
	return D2RL::Threads::Result::Success;  // the next update is run by the test
}

void Pass() {
	stash_affinity::detail::Update(nullptr, reinterpret_cast<void*>(stash_affinity::detail::g_generation.load()));
}

void Ui(const char* command, const char* text) {
	const D2RL::SharedEvents::UiMessageEvent event {.structSize = sizeof(D2RL::SharedEvents::UiMessageEvent),
	                                                .target = "PanelManager", .command = command, .text = text};
	stash_tabs::OnUiMessage(nullptr, &event, nullptr);
}

// A new stack of 100 lands in the inventory; the passes until it is cut
void NewStack() {
	g_hasBig = false;
	Pass();
	g_hasBig = true;
	g_withdrawn = 0;
}

}  // namespace

// The rest of the affinity, outside this check
namespace stash_affinity::detail {
auto NoteInventory(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> IterationAction {
	auto& list = *static_cast<NotedList*>(user);
	list.item[list.count++] = Noted {item->runtimeId, item->code, item->handle};
	return IterationAction::Continue;
}
auto ReadStash(const D2RL::PluginContext*, const items::ItemInfo*, void*) noexcept -> IterationAction { return IterationAction::Continue; }
auto FindStored(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> IterationAction {
	auto& source = *static_cast<Find*>(user);
	if (source.id == item->runtimeId) source.info = *item;
	return IterationAction::Stop;
}
auto Quantity(D2RL::ItemHandle) noexcept -> int32_t { return 100; }
auto QuickWithdraw(D2RL::PlayerHandle, const items::ItemInfo&, int32_t, uint32_t) noexcept -> bool { return true; }
auto Move(D2RL::PlayerHandle, D2RL::ItemHandle, const items::ItemDestination&) noexcept -> items::Result { return items::Result::Success; }
auto Route(D2RL::PlayerHandle, items::ItemInfo, uint32_t) noexcept -> bool { return false; }
uint32_t refreshed = 0;
void ResendCursor(D2RL::PlayerHandle, uint32_t id) noexcept { refreshed = id; }
void StackNow(const D2RL::PluginContext*, void*) noexcept {}
void ApplyGuestDrop(Peer&, D2RL::PlayerHandle, const HandDrop&) noexcept {}
void Swap(D2RL::PlayerHandle, uint32_t) noexcept {}
void Tidy(D2RL::PlayerHandle, uint32_t, bool) noexcept {}
void Withdraw(D2RL::PlayerHandle, const Noted& noted) noexcept { g_withdrawn += noted.runtimeId == BigId ? 1 : 0; }
auto Listed(const NotedList& list, uint32_t runtimeId) noexcept -> bool {
	for (uint32_t i = 0; i < list.count; ++i) {
		if (list.item[i].runtimeId == runtimeId) {
			return true;
		}
	}
	return false;
}
}  // namespace stash_affinity::detail

int main() {
	static constexpr D2RL::InventoryService Inventory {.serviceSize = D2RL::InventoryServiceSize,
	                                                   .serviceVersion = D2RL::InventoryService::AbiVersion,
	                                                   .getLocalPlayer = LocalPlayer, .forEachInventoryItem = ForEach};
	static constexpr D2RL::ThreadService Threads {.serviceSize = D2RL::ThreadServiceSize,
	                                              .serviceVersion = D2RL::ThreadService::AbiVersion, .runOnGameThread = Queue};
	stash_affinity::detail::g_inventory = &Inventory;
	stash_affinity::detail::g_threads = &Threads;
	stash_affinity::detail::g_generation = 1;
	stash_tabs::g_pages = pd2::affinity::BossingPage + 1;
	static constexpr D2RL::ItemService service {};
	stash_affinity::detail::g_items = &service;
	g_hasBig = true;
	Check(!stash_affinity::RefuseGuestDeposit(Player, BigId, 0, 0), "a matching backpack source passes");
	Check(stash_affinity::RefuseGuestDeposit(Player, BigId, 1, 0), "a stale backpack cell is refused");
	Check(stash_affinity::RefuseGuestDeposit(Player, BigId + 1, 0, 0), "an unknown source is refused");
	for (uint32_t grid : {2u, 3u}) {
		stash_affinity::detail::refreshed = 0;
		Check(stash_affinity::RefuseGuestDeposit(Player, BigId, 0, grid) && stash_affinity::detail::refreshed == BigId,
		      "non-backpack quick input refused and refreshed");
	}
	g_hasBig = false;

	Ui("OpenPanel", stash_tabs::Panel);
	Ui("OpenPanel", "core-ui/StashTabMaps");
	Check(stash_affinity::detail::g_open.load(), "the Maps tab opens the affinity");

	NewStack();
	g_readFails = true;
	Pass();
	Check(g_withdrawn == 0, "a failed stash read withdraws nothing");
	Pass();
	Check(g_withdrawn == 1, "the next good read withdraws the stack once");
	Pass();
	Check(g_withdrawn == 1, "and not again");

	for (const char* open : {"core-ui/StashTabMaps", "core-ui/StashTabBossing", "core-ui/StashPadMaps", "core-ui/StashPadBossing"}) {
		std::printf("%s, then the stash closes (Esc, I, its X, pad B and Start all send ClosePanel)\n", open);
		Ui("OpenPanel", stash_tabs::Panel);
		Ui("OpenPanel", open);
		Ui("ClosePanel", stash_tabs::Panel);
		Check(!stash_affinity::detail::g_open.load() && stash_affinity::ViewPage() == 0, "a closed stash shows no tab");
		NewStack();
		Pass();
		Pass();
		Check(g_withdrawn == 0, "a stack new while the stash is closed waits");
		Ui("OpenPanel", stash_tabs::Panel);
		Check(stash_affinity::detail::g_open.load(), "the stash opens again on its tab");
		Pass();
		Pass();
		Check(g_withdrawn == 1, "the stack is withdrawn once the tab shows");
	}
	std::printf(g_failures == 0 ? "all passed\n" : "%d failed\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
