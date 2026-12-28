// core-ui-hotkeys.toml and what the hotkeys make of it (#3880): the real Install reads a file with rebound actions, reports the
// binds in force, and a stash bind on the left button plays the item's drop sound. No game.
#define _CRT_SECURE_NO_WARNINGS
#define g_part g_lockPart
#include "../core-ui/inventory_lock.cpp"
#undef g_part
#include "../core-ui/hotkeys.cpp"

#include <cstdio>
#include <filesystem>
#include <fstream>

// The other parts these two files call; none of them reads the config or plays a sound
namespace stash_affinity {
auto ViewPage() noexcept -> uint32_t { return 0; }
auto WantedBase() noexcept -> uint32_t { return 0; }
auto Resend(uint32_t) noexcept -> bool { return false; }
auto StackOnto(uint32_t, uint32_t) noexcept -> bool { return false; }
auto StackCount(D2RL::ItemHandle) noexcept -> int32_t { return 1; }
auto CutToCube(D2RL::PlayerHandle, const D2RL::Items::ItemInfo&, int32_t, int32_t) noexcept -> D2RL::Items::Result { return D2RL::Items::Result::Conflict; }
auto TakeOut(uint32_t) noexcept -> bool { return false; }
void RefreshGuest(D2RL::PlayerHandle, const GuestWithdrawal&) noexcept {}
void WithdrawGuest(D2RL::PlayerHandle, const GuestWithdrawal&) noexcept {}
auto StackGuest(D2RL::PlayerHandle, uint32_t, uint32_t, uint32_t) noexcept -> bool { return false; }
auto RefuseGuestPut(D2RL::PlayerHandle, uint32_t, uint32_t, uint32_t) noexcept -> bool { return false; }
auto RefuseGuestDeposit(D2RL::PlayerHandle, uint32_t, uint32_t, uint32_t) noexcept -> bool { return false; }
auto SendGuestDeposit(uint32_t, uint32_t, int32_t, int32_t) noexcept -> bool { return false; }
}
uint64_t stash_tabs::OrdinaryView(bool, uint32_t) noexcept { return 0; }
uint64_t stash_tabs::StockView() noexcept { return 0; }
bool guest_stash::Resolve(uint64_t) noexcept { return false; }
void guest_stash::TryMove(void*, uint64_t, void*, Container) noexcept {}
bool guest_stash::StartWithdrawal(void*, uint64_t, void*, Container, bool) noexcept { return false; }
bool guest_stash::Selected(Container, uint32_t&) noexcept { return false; }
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
using ItemInteractions::Modifier;
using ItemInteractions::ModifierBit;
constexpr PlayerHandle Player = 21;
constexpr uint32_t ItemId = 77;
constexpr int DropSound = 41;
Items::ItemInfo item {.structSize = Items::ItemInfoSize, .handle = 17, .code = Items::MakeItemCode('c', 'a', 'p', ' '), .runtimeId = ItemId,
                      .container = Items::ItemContainer::Inventory, .quantity = 1};
Items::ItemInfo almanac {.structSize = Items::ItemInfoSize, .handle = 18, .code = Items::MakeItemCode('r', 'i', 'd', ' '), .runtimeId = 78,
                         .container = Items::ItemContainer::Inventory, .quantity = 1};
ItemInteractions::ItemInteractionCallback click = nullptr;
int sound = 0, moves = 0, failures = 0;

void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	failures += ok ? 0 : 1;
}

// Install with this config file; the report it leaves
auto Installed(const PluginContext& context, const std::filesystem::path& folder, const char* config) -> std::string {
	std::ofstream(folder / "core-ui-hotkeys.toml", std::ios::binary) << config;
	char report[512] = "";
	hotkeys::Install(&context, report, sizeof report);
	std::printf("      %s\n", report);
	return report;
}

// A left click on the item with these modifiers held: the sound it plays, 0 for none
auto Click(uint32_t mods) -> int {
	const ItemInteractions::ItemInteractionEvent event {.structSize = sizeof event, .player = Player, .item = item.handle,
	    .action = ItemInteractions::Action::Activate, .inputSource = ItemInteractions::InputSource::KeyboardMouse, .modifiers = mods,
	    .container = Items::ItemContainer::Inventory};
	sound = moves = 0;
	return click(nullptr, &event, nullptr) == ItemInteractions::Decision::Consume && moves == 1 ? sound : -1;
}

}  // namespace

int main() {
	InventoryService inventory {.serviceSize = InventoryServiceSize, .serviceVersion = InventoryService::AbiVersion};
	inventory.getLocalPlayer = [](const PluginContext*, PlayerHandle* out) noexcept { *out = Player; return Inventory::Result::Success; };
	inventory.forEachInventoryItem = [](const PluginContext* ctx, PlayerHandle, const Inventory::ItemFilter*, Inventory::ItemCallback visit, void* user) noexcept {
		if (visit(ctx, &item, user) == Inventory::IterationAction::Continue) visit(ctx, &almanac, user);
		return Inventory::Result::Success;
	};
	ItemService itemService {.serviceSize = ItemServiceSize, .serviceVersion = ItemService::AbiVersion};
	itemService.getItemInfo = [](const PluginContext*, ItemHandle, Items::ItemInfo* out) noexcept { *out = item; return Items::Result::Success; };
	itemService.executeExistingItemTransaction = [](const PluginContext*, const Items::ExistingItemTransaction*, Items::ExistingItemTransactionResult*) noexcept {
		++moves;
		return Items::Result::Success;
	};
	ThreadService threads {.serviceSize = ThreadServiceSize, .serviceVersion = ThreadService::AbiVersion};
	threads.runOnGameThread = threads.runOnUiThread = [](const PluginContext* ctx, Threads::Callback fn, void* data) noexcept {
		fn(ctx, data);
		return Threads::Result::Success;
	};
	LifecycleService lifecycle {.serviceSize = LifecycleServiceSize, .serviceVersion = LifecycleService::AbiVersion};
	lifecycle.registerGameplayEventListener = [](const PluginContext*, const Lifecycle::GameplayEventListener*, Lifecycle::ListenerHandle*) noexcept {
		return Lifecycle::Result::Success;
	};
	ItemInteractionService interactions {.serviceSize = ItemInteractionServiceSize, .serviceVersion = ItemInteractionService::AbiVersion};
	interactions.registerListener = [](const PluginContext*, const ItemInteractions::ItemInteractionListener* listener, ItemInteractions::ListenerHandle*) noexcept {
		click = listener->callback;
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
	const auto folder = std::filesystem::temp_directory_path() / ("pd2r_hotkey_config_check_" + std::to_string(GetCurrentProcessId()));
	std::filesystem::create_directory(folder);
	const std::wstring config = (folder / "core-ui.toml").wstring();
	const PluginContext context {.contextSize = PluginContextSize, .api = &api, .exeBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)),
	                             .pluginConfigPath = config.c_str()};

	Check(Installed(context, folder, "").find("drop ctrl+right, stash shift+right, cube ctrl+shift+right, identify shift+left ") != std::string::npos,
	      "the report names the default binds");
	Check(Installed(context, folder, "stash = \"alt+left\"\ncube = \"off\"\n").find("drop ctrl+right, stash alt+left, cube off, identify shift+left ") !=
	          std::string::npos, "the report names the player's binds");
	Installed(context, folder, "drop = 'off'\nstash = 'Alt + Left'  # mine\ncube = 'nonsense'\n");
	using hotkeys::Act;
	Check(!hotkeys::g_binds[static_cast<int>(Act::Drop)].on, "'off' in single quotes turns an action off");
	Check(hotkeys::Match(ModifierBit(Modifier::Alt), false) == static_cast<int>(Act::Stash), "a bind in single quotes is read");
	Check(hotkeys::Match(ModifierBit(Modifier::Control) | ModifierBit(Modifier::Shift), true) == static_cast<int>(Act::Cube),
	      "a bind that is none keeps the default");

	// The clicked item in the grid under the mouse, as D2R holds it
	static uint8_t unit[0x40] {};
	*reinterpret_cast<uint32_t*>(unit + d2r::rva::UnitIdField) = ItemId;
	static void* table[0x110 / sizeof(void*)] {};
	hotkeys::g_rightTarget = unit;
	table[hotkeys::SlotRightClick / sizeof(void*)] = hotkeys::g_rightTarget;
	table[hotkeys::SlotItemAt / sizeof(void*)] = reinterpret_cast<void*>(+[](void*, uint64_t*) noexcept -> void* { return unit; });
	static void* grid = table;
	static void* manager[2] = {nullptr, &grid};
	hotkeys::g_hoveredOffset = sizeof(void*);
	hotkeys::g_manager = []() noexcept { return reinterpret_cast<uint8_t*>(manager); };
	hotkeys::g_itemSound = [](void*) noexcept { return DropSound; };
	hotkeys::g_play = [](int id, void*, int, int, char) noexcept { sound = id; };
	hotkeys::g_panel = [](int id) noexcept -> uint8_t { return id == hotkeys::PanelStash; };
	Check(Click(ModifierBit(Modifier::Alt)) == DropSound, "a stash move on the left button plays the item's drop sound");
	Check(Click(ModifierBit(Modifier::Shift)) == hotkeys::SoundIdentify, "identify keeps its own sound");

	std::filesystem::remove_all(folder);
	std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
