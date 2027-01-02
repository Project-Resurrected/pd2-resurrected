// #2191. Exercise the actual channel callbacks with an SDK peer directory
// and a deferred game queue. No native game pointers are needed.
#include "../core-ui/inventory_lock.cpp"

namespace stash_affinity {
uint32_t ViewPage() noexcept { return 0; }
uint32_t WantedBase() noexcept { return 0; }
bool StackOnto(uint32_t, uint32_t) noexcept { return false; }
bool Resend(uint32_t) noexcept { return false; }
bool TakeOut(uint32_t) noexcept { return false; }
void RefreshGuest(D2RL::PlayerHandle, const GuestWithdrawal&) noexcept {}
void WithdrawGuest(D2RL::PlayerHandle, const GuestWithdrawal&) noexcept {}
bool StackGuest(D2RL::PlayerHandle, uint32_t, uint32_t, uint32_t) noexcept { return false; }
bool RefuseGuestPut(D2RL::PlayerHandle, uint32_t, uint32_t, uint32_t) noexcept { return false; }
bool RefuseGuestDeposit(D2RL::PlayerHandle, uint32_t, uint32_t, uint32_t) noexcept { return false; }
}
uint64_t stash_tabs::StockView() noexcept { return 0; }

namespace {
using namespace inventory_lock;
namespace impl = inventory_lock::stock_impl;
using namespace inventory_lock::stock;
using Peer = D2RL::Network::PeerHandle;
using Player = D2RL::PlayerHandle;
using Result = D2RL::Network::Result;
struct Work {
	D2RL::Threads::Callback fn {};
	void* token {};
	void Run() const { fn(nullptr, token); }
};
Work queued;
constexpr Peer Full = MaxGuests, Extra = Full + 1;
std::array<Player, Full + 20> players {};
std::array<Result, Full + 20> errors {};
Peer unresolved {};
std::array<bool, 512> gone {}; // player handles whose unit has left the host game
Peer acknowledged {};
unsigned lookups {};

void Start() {
	OnGameLeft(nullptr, nullptr, nullptr);
	static uint64_t session = 0;
	g_session = ++session;
	players = {};
	errors = {};
	unresolved = 0;
	gone = {};
	queued = {};
}

bool Sync(Peer peer, Player player) {
	players[peer] = player;
	acknowledged = 0;
	const uint64_t update = 2;
	OnHostMessage(nullptr, 0, peer, SetGuestLock, &update, sizeof(update), nullptr);
	const auto work = queued;
	queued = {};
	if (work.fn != ApplyGuestState) return false;
	work.Run();
	return acknowledged == peer && g_guests.PeerFor(player) == peer;
}

impl::Pending* Find(Peer peer) {
	for (auto& p : impl::pending) if (p.peer == peer) return &p;
	return nullptr;
}

bool ArmPeer(Peer peer, uint64_t serial) {
	const Click click {serial, 2, 7, 640, 5, 5};
	OnHostMessage(nullptr, 0, peer, Arm, &click, sizeof(click), nullptr);
	const auto* p = Find(peer);
	return p && p->gate.phase == Phase::Armed && p->gate.click.serial == serial;
}

// One host game, a fresh guest per join and no disconnect event. The loader
// may forget the departed peer, or keep answering for it. The unit is gone.
enum class Leave { Forgotten, Cached, Unresolved, Busy, NotConnected };
bool Sequential(Leave leave) {
	Start();
	unsigned admitted = 0, firstFailure = 0, pruned = 0;
	for (unsigned i = 1; i <= 20; ++i) {
		if (i > 1) {
			gone[100 + i - 1] = true;
			if (leave == Leave::Forgotten) players[i - 1] = 0;
			else if (leave == Leave::Unresolved) unresolved = i - 1;
			else if (leave == Leave::Busy) errors[i - 1] = Result::Busy;
			else if (leave == Leave::NotConnected) errors[i - 1] = Result::NotConnected;
		}
		if (!Sync(i, 100 + i)) break;
		if (i > 1 && !g_guests.Version(i - 1)) ++pruned;
		if (ArmPeer(i, 1)) ++admitted;
		else if (!firstFailure) firstFailure = i;
	}
	std::printf("leave %d: %u pruned, %u armed, first rejection %u\n", static_cast<int>(leave), pruned, admitted,
	            firstFailure);
	return admitted == 20 && pruned == 19;
}

// Stand in only for the native take. Use the real challenge, reply,
// scheduling and ticket consumption paths on either side of it.
Reply OfferPeer(Peer peer) {
	auto* p = Find(peer);
	if (!p || !p->gate.Begin(GetTickCount64(), ++impl::nextTicket)) return {};
	const Challenge key {p->gate.click.serial, p->gate.ticket};
	if (!p->gate.Advance(Phase::Running, Phase::Offered, key, GetTickCount64())) return {};
	p->receipt.peer = peer;
	p->receipt.added.Add(9);
	return {key, p->receipt.added, 0};
}

Work ConfirmPeer(Peer peer, const Reply& reply) {
	OnHostMessage(nullptr, 0, peer, Confirm, &reply, sizeof(reply), nullptr);
	const auto work = queued;
	queued = {};
	return work;
}

bool Concurrent() {
	Start();
	// Unverified messages must never reserve a slot.
	for (Peer peer = 10; peer <= Full + 10; ++peer)
		if (ArmPeer(peer, 1) || Find(peer)) return false;
	for (Peer peer = 1; peer <= Full; ++peer)
		if (!Sync(peer, 100 + peer) || !ArmPeer(peer, 1)) return false;
	const auto live = OfferPeer(2);
	if (!live.challenge.ticket || Sync(Extra, 100 + Extra) || ArmPeer(Extra, 1)) return false;
	// Busy does not establish departure. A later definitive stale result does.
	errors[1] = Result::Busy;
	if (Sync(Extra, 100 + Extra) || !Find(1) || Find(1)->gate.phase != Phase::Armed) return false;
	errors[1] = Result::Success;
	unresolved = 1;
	if (Sync(Extra, 100 + Extra) || !Find(1) || Find(1)->gate.phase != Phase::Armed) return false;
	unresolved = 0;
	errors[1] = Result::StaleHandle;
	if (!Sync(Extra, 100 + Extra) || Find(1) || !ArmPeer(Extra, 1) || !Sync(2, 102)) return false;
	for (Peer peer = 3; peer <= Full; ++peer)
		if (!Find(peer) || Find(peer)->gate.phase != Phase::Armed) return false;
	if (ConfirmPeer(Extra, live).fn || ConfirmPeer(2, live).fn != impl::Apply) return false;
	return !ConfirmPeer(2, live).fn && !ArmPeer(1, 2);
}

bool Reuse() {
	Start();
	if (!Sync(1, 101) || !ArmPeer(1, 80)) return false;
	const auto prior = OfferPeer(1);
	const auto late = ConfirmPeer(1, prior);
	if (late.fn != impl::Apply) return false;
	// Same peer handle, different resolved player, serial restarts at one.
	if (!Sync(1, 201) || !ArmPeer(1, 1)) return false;
	const auto current = OfferPeer(1);
	if (!current.challenge.ticket || current.challenge.ticket == prior.challenge.ticket ||
	    ConfirmPeer(1, prior).fn || ConfirmPeer(1, current).fn != impl::Apply) return false;
	const auto reads = lookups;
	late.Run();
	if (lookups != reads || !Find(1) || Find(1)->gate.phase != Phase::Queued ||
	    Find(1)->gate.ticket != current.challenge.ticket) return false;
	// A different peer takes the retired slot after another missing disconnect.
	players[1] = 0;
	if (!Sync(2, 202) || Find(1) || !ArmPeer(2, 1)) return false;
	const auto replacement = OfferPeer(2);
	if (ConfirmPeer(2, current).fn || ConfirmPeer(1, current).fn) return false;
	const auto next = ConfirmPeer(2, replacement);
	if (next.fn != impl::Apply) return false;
	Start();
	if (!Sync(2, 202) || !ArmPeer(2, 1)) return false;
	const auto before = lookups;
	next.Run();
	return lookups == before && Find(2) && Find(2)->gate.phase == Phase::Armed;
}

bool Disconnect() {
	Start();
	if (!Sync(1, 101) || !Sync(2, 102) || !ArmPeer(1, 1) || !ArmPeer(2, 1)) return false;
	const D2RL::Network::ConnectionEvent event {.peer = 1, .state = D2RL::Network::ConnectionState::Disconnected};
	OnConnection(nullptr, &event, nullptr);
	if (queued.fn != ForgetGuest || Find(1) || ArmPeer(1, 2)) return false;
	queued.Run();
	queued = {};
	return !g_guests.Version(1) && Find(2) && Find(2)->gate.phase == Phase::Armed;
}
}

int main() {
	D2RL::ThreadService threads {};
	threads.runOnGameThread = [](const D2RL::PluginContext*, D2RL::Threads::Callback fn, void* token) noexcept {
		if (queued.fn) return D2RL::Threads::Result::Busy;
		queued = {fn, token};
		return D2RL::Threads::Result::Success;
	};
	D2RL::NetworkService network {};
	network.getPeerPlayer = [](const D2RL::PluginContext*, D2RL::Network::ChannelHandle, Peer peer, Player* player) noexcept {
		++lookups;
		if (errors[peer] != Result::Success) return errors[peer];
		*player = peer == unresolved ? D2RL::InvalidPlayerHandle : players[peer];
		return players[peer] ? Result::Success : Result::NotFound;
	};
	network.sendToClient = [](const D2RL::PluginContext*, D2RL::Network::ChannelHandle, Peer peer, uint16_t id,
	                          const void*, uint32_t) noexcept {
		if (id == AckGuestLock) acknowledged = peer;
		return Result::Success;
	};
	D2RL::InventoryService inventory {};
	inventory.forEachInventoryItem = [](const D2RL::PluginContext*, Player player, const D2RL::Inventory::ItemFilter*,
	                                    D2RL::Inventory::ItemCallback, void*) noexcept {
		return player < gone.size() && gone[player] ? D2RL::Inventory::Result::NotFound : D2RL::Inventory::Result::Success;
	};
	impl::inventoryService = &inventory;
	g_network = &network;
	g_threads = &threads;
	impl::enabled = true;
	for (auto leave : {Leave::Forgotten, Leave::Cached, Leave::Unresolved, Leave::Busy, Leave::NotConnected})
		if (!Sequential(leave)) return 1;
	if (!Concurrent()) return 2;
	if (!Reuse()) return 3;
	if (!Disconnect()) return 4;
	return 0;
}
