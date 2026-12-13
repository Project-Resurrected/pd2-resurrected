// Drive the actual pad listener through the guest channel and the separate local stash queue.
#include "../core-ui/pad_binds.cpp"
#include "../core-ui/binds/transfer.cpp"

namespace {
using namespace D2RL;
using namespace ItemInteractions;
using C = Items::ItemContainer;
bool chord, busy;
unsigned sent, cancelled, looked;
void* queued;
Items::ItemInfo source {};
}

bool controller_split::ModifierAndRbHeld() noexcept { return chord; }
bool controller_split::RbAloneHeld() noexcept { return false; }
void stash_tabs::CancelBaseStep() noexcept { ++cancelled; }
bool hotkeys::StashBindIsShiftRight() noexcept { return false; }
bool hotkeys::CubeSplit(PlayerHandle, const Items::ItemInfo&, Items::Result*, bool) noexcept { return false; }
bool hotkeys::SendGuestTransfer(pd2::hotkey_gate::Act act, const Items::ItemInfo& item) noexcept {
	return act == pd2::hotkey_gate::Act::Cube && binds::Send(item);
}
void hotkeys::binds::Execute(PlayerHandle, const Request&) noexcept {}

int main() {
	using namespace pad_binds;
	ItemService service {};
	service.getItemInfo = [](const PluginContext*, ItemHandle, Items::ItemInfo* out) noexcept {
		*out = source;
		return Items::Result::Success;
	};
	g_items = &service;
	NetworkService net {};
	net.sendToHost = [](const PluginContext*, Network::ChannelHandle, uint16_t, const void* data, uint32_t) noexcept {
		if (hotkeys::binds::Matches(*static_cast<const hotkeys::binds::Request*>(data), source)) ++sent;
		return Network::Result::Success;
	};
	hotkeys::binds::network = &net;
	hotkeys::binds::active = true;
	ItemInteractionEvent event {.action = Action::Activate, .inputSource = InputSource::Controller};
	auto activate = [&] { return OnActivate(nullptr, &event, nullptr) == Decision::Consume; };
	source.code = 42;
	source.runtimeId = 7;
	source.quantity = 1;
	event.container = source.container = C::Inventory;
	chord = true;
	if (activate()) return 1;  // local
	hotkeys::binds::guest = true;
	if (activate()) return 2;  // no handshake
	hotkeys::binds::session = 1;
	chord = false;
	if (activate()) return 3;
	chord = true;
	event.inputSource = InputSource::KeyboardMouse;
	if (activate()) return 4;
	event.inputSource = InputSource::Controller;
	source.code = hotkeys::binds::Box;
	if (activate()) return 5;
	source.code = 42;
	if (!activate()) return 6;
	event.container = C::Cube;
	if (activate()) return 7;
	source.container = C::Cube;
	if (!activate() || sent != 2 || cancelled) return 8;

	ThreadService threads {};
	threads.runOnGameThread = [](const PluginContext*, Threads::Callback, void* token) noexcept {
		queued = token;
		return busy ? Threads::Result::Busy : Threads::Result::Success;
	};
	g_threads = &threads;
	InventoryService inventory {};
	inventory.forEachInventoryItem = [](const PluginContext*, PlayerHandle, const Inventory::ItemFilter*,
	                                    Inventory::ItemCallback, void*) noexcept {
		++looked;
		return Inventory::Result::Success;
	};
	g_inventory = &inventory;
	event.container = source.container = C::PersonalStash;
	source.quantity = 40;
	if (!activate() || !queued) return 9;
	const auto old = queued;
	if (!activate() || queued != old) return 10;
	GameLeft(nullptr, nullptr, nullptr);
	busy = true;
	if (!activate() || g_pending) return 11;
	busy = false;
	if (!activate() || queued == old) return 12;
	MoveNow(nullptr, old);
	if (looked || !g_pending) return 13;
	MoveNow(nullptr, queued);
	MoveNow(nullptr, queued);
	return looked == 1 && !g_pending && sent == 2 ? 0 : 14;
}
