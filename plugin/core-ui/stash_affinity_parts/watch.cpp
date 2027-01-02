// The watch's update, remote peers and the host messages.
// Moved verbatim from stash_affinity.cpp (#2198).
#include "shared.h"
#include "../inventory_lock.h"
#include "peer_left.h"
#include <algorithm>
#include <cstring>
#include <iterator>
#include <utility>

namespace stash_affinity {

namespace detail {

void ResetPass() noexcept {
	g_pass.foundCount = 0;
	g_pass.reservedCount = 0;
	for (auto& page : g_pass.used) {
		for (uint32_t& row : page) {
			row = 0;
		}
	}
	for (auto& page : g_pass.at) {
		for (auto& row : page) {
			for (int32_t& cell : row) {
				cell = -1;
			}
		}
	}
}

void Glow(uint32_t code) noexcept {
	const auto category = aff::HomeOf(code).category;
	if (category == aff::Category::None) return;
	g_glow.fetch_or(category == aff::Category::Bossing ? GlowBossing : GlowMaps);
	if (const aff::Base b = aff::BaseOf(code); b.tier >= 0) {
		g_mapGlow[b.tier].fetch_or(1u << b.index);
	}
}

// Track deposits even on an ordinary tab. Only the withdrawal backstop needs an open reserved tab.
// A previous snapshot supplies runtime id and code only. ReadStash matches both on this player's current items.
void WatchPlayer(D2RL::PlayerHandle player, NotedList& previous, NotedList& saved, uint32_t& shown,
                 uint32_t update, Peer* peer = nullptr, net::PeerHandle handle = net::InvalidPeerHandle) noexcept {
	NotedList now;
	if (g_inventory->forEachInventoryItem(g_context, player, &InventoryOnly, NoteInventory, &now) != D2RL::Inventory::Result::Success) {
		return;
	}
	g_pass.gone.count = 0;
	for (uint32_t i = 0; i < previous.count; ++i) {
		bool kept = false;
		for (uint32_t j = 0; j < now.count && !kept; ++j) {
			kept = now.item[j].runtimeId == previous.item[i].runtimeId;
		}
		if (!kept) {
			g_pass.gone.item[g_pass.gone.count++] = previous.item[i];
		}
	}
	// stacks past WithdrawMax new in the inventory (#1763); kept ones that left it may be tried again later
	// with the stash closed they wait unnoted: a 50 on the cursor out of a panel was dropped by the next click (Slot5)
	NotedList big;
	NotedList kept;
	NotedList noted;
	const bool open = peer ? peer->open.load() : g_open.load();
	for (uint32_t j = 0; j < now.count; ++j) {
		const Noted& n = now.item[j];
		if (Listed(saved, n.runtimeId)) {
			kept.item[kept.count++] = n;
		} else if (!Listed(previous, n.runtimeId) && aff::StackCap(n.code) > aff::WithdrawMax && aff::Stacks(n.code) &&
		           Quantity(n.handle) > aff::WithdrawMax) {
			if (!open) {
				continue;
			}
			big.item[big.count++] = n;
		}
		noted.item[noted.count++] = n;
	}
	const uint32_t want = peer ? peer->want.load() : g_want.load();
	const bool swap = want != shown, tidy = open && update % TidyEvery == 0;
	if (g_pass.gone.count == 0 && !swap && !tidy && big.count == 0) {
		saved = kept;
		previous = noted;
		return;
	}
	const auto current = [&] {
		return !peer || (!peer->reset.load() && peer->handle.load() == handle);
	};
	const auto read = [&] {
		ResetPass();
		return g_inventory->forEachInventoryItem(g_context, player, &StashOnly, ReadStash, &g_pass) ==
		       D2RL::Inventory::Result::Success && current();
	};
	if (!read()) return;  // retry from the previous inventory snapshot
	if (swap) {
		Swap(player, want);
		shown = want;
		// The swap can also move a just-deposited map. Refresh its cell before routing it.
		if (g_pass.foundCount && !read()) return;
	}
	saved = kept;
	previous = noted;
	for (uint32_t i = 0; i < g_pass.foundCount && current(); ++i) {
		const auto& item = g_pass.found[i];
		if (!Route(player, item, shown)) continue;
		if (!peer) {
			Glow(item.code);
		} else if (current()) {
			g_network->sendToClient(g_context, g_channel, handle, MessageGlow, &item.code, sizeof(item.code));
		}
	}
	for (uint32_t i = 0; i < big.count && current(); ++i) {
		if (!peer) {
			Withdraw(player, big.item[i]);
		} else if (peer->open.load()) {
			items::ItemInfo item {.structSize = items::ItemInfoSize};
			if (g_items->getItemInfo(g_context, big.item[i].handle, &item) == items::Result::Success &&
			    !QuickWithdraw(player, item, Quantity(item.handle), shown) && saved.count < MaxNoted) {
				saved.item[saved.count++] = big.item[i];
			}
		}
	}
	if (tidy && current()) {
		if (peer) {
			// Routing and withdrawal may have consumed items from this snapshot.
			D2RL::ItemHandle held {};
			if (g_inventory->getCursorItem(g_context, player, &held) != D2RL::Inventory::Result::NotFound) return;
			g_pass.gone.count = 0;
			if ((g_pass.foundCount || big.count || swap) && !read()) return;
			std::lock_guard lock(g_peerLock);
			if (!current() || peer->page <= 1 || peer->want != shown) return;
		}
		Tidy(player, shown, peer != nullptr);
	}
}

// Consume once on the next game update, even when the peer or item can no longer be resolved.
// No quantity, destination cell or player handle comes from the guest.
void DepositNow(Peer& peer, net::PeerHandle handle, D2RL::PlayerHandle player, const DepositRequest& request) noexcept {
	if (!request.id || peer.reset || peer.handle != handle || !peer.open || peer.shown != request.base || peer.want != request.base) return;
	Find source {.id = request.id};
	D2RL::ItemHandle held {};
	if (g_inventory->getCursorItem(g_context, player, &held) != D2RL::Inventory::Result::NotFound ||
	    g_inventory->forEachInventoryItem(g_context, player, &InventoryOnly, FindStored, &source) != D2RL::Inventory::Result::Success) return;
	const auto& item = source.info;
	if (item.runtimeId != request.id || item.container != C::Inventory || item.code != request.code ||
	    item.x != request.x || item.y != request.y || !inventory_lock::GuestMoveAllowed(player, item.runtimeId, item.y) ||
	    aff::HomeOf(item.code).category == aff::Category::None) return;
	g_pass.gone.count = 0;
	ResetPass();
	if (g_inventory->forEachInventoryItem(g_context, player, &StashOnly, ReadStash, &g_pass) != D2RL::Inventory::Result::Success) return;
	{
		std::lock_guard lock(g_peerLock);
		if (peer.reset || peer.handle != handle || peer.page != request.page || peer.want != request.base) return;
	}
	if (!Route(player, item, peer.shown)) return;
	// The watch already sampled this backpack. Do not route the same move again next tick.
	for (uint32_t i = 0; i < peer.noted.count; ++i) {
		if (peer.noted.item[i].runtimeId == item.runtimeId) {
			peer.noted.item[i] = peer.noted.item[--peer.noted.count];
			break;
		}
	}
	++g_deposited;
	if (!peer.reset && peer.handle == handle) {
		g_network->sendToClient(g_context, g_channel, handle, MessageGlow, &item.code, sizeof(item.code));
	}
}

// Keep the #2186 inventory backstop for alternate moves. Intercepted guest
// takes finish on the game thread before this pass and leave at most 50.
void UpdatePeers(D2RL::PlayerHandle local) noexcept {
	if (g_network == nullptr) {
		return;
	}
	// Without a local player there can be several games. A player handle that names two guests names neither.
	D2RL::PlayerHandle players[MaxPeers] {};
	for (int i = 0; i < MaxPeers && !g_localSeen; ++i) {
		const net::PeerHandle handle = g_peers[i].handle.load();
		if (handle != net::InvalidPeerHandle) g_network->getPeerPlayer(g_context, g_channel, handle, &players[i]);
	}
	for (Peer& peer : g_peers) {
		const net::PeerHandle handle = peer.handle.load();
		if (handle == net::InvalidPeerHandle) continue;
		DepositRequest request {};
		{
			std::lock_guard lock(g_peerLock);
			if (peer.handle != handle) continue;
			// A disconnect after taking this request must leave reset set,
			// even if the next connection gets the same numeric handle.
			if (peer.reset.exchange(false) || handle != peer.seen) {
				peer.seen = handle;
				peer.owner = D2RL::InvalidPlayerHandle;
				peer.drop = {};
				peer.noted.count = peer.kept.count = 0;
				peer.shown = 0;
			}
			request = std::exchange(peer.pending, DepositRequest {});
		}
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		if (g_network->getPeerPlayer(g_context, g_channel, handle, &player) != net::Result::Success ||
		    player == D2RL::InvalidPlayerHandle || player == local || std::count(std::begin(players), std::end(players), player) > 1) {
			std::lock_guard lock(g_peerLock);
			// A missed update may refresh the cursor later, never replay a merge.
			if (peer.handle == handle && !peer.reset && peer.drop.cursor) peer.drop.target = 0;
			continue;  // the host's own in-process connection is the local player, handled by Update
		}
		HandDrop drop {};
		{
			std::lock_guard lock(g_peerLock);
			if (peer.handle != handle || peer.reset) continue;
			if (peer.owner == player) {
				drop = peer.drop;
			} else if (peer.owner != D2RL::InvalidPlayerHandle) {
				// A different player cannot inherit requests or a backpack snapshot.
				request = {};
				peer.noted.count = peer.kept.count = 0;
				peer.shown = 0;
			}
			peer.drop = {};
			peer.owner = player;
		}
		if (drop.cursor) ApplyGuestDrop(peer, player, drop);
		WatchPlayer(player, peer.noted, peer.kept, peer.shown, g_updates.load(), &peer, handle);
		DepositNow(peer, handle, player, request);
	}
}

void Update(const D2RL::PluginContext*, void* user) noexcept {
	const auto generation = reinterpret_cast<uintptr_t>(user);
	if (generation != g_generation.load()) {
		return;  // a newer game started its own watch
	}
	if (const auto queued = g_threads->runOnGameThread(g_context, Update, user); queued != D2RL::Threads::Result::Success) {
		if (!g_stopped.exchange(true)) {
			plog::Info("affinity: the watch stopped (%u) until the next game", static_cast<uint32_t>(queued));
		}
		return;
	}
	if (generation != g_seen) {  // a new game: runtime ids from the last one mean nothing here
		g_seen = generation;
		g_noted.count = 0;
		g_kept.count = 0;
		g_shown = 0;
		g_failLogged = {};
	}
	const uint32_t update = ++g_updates;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (g_inventory->getLocalPlayer(g_context, &player) != D2RL::Inventory::Result::Success) {
		g_noted.count = 0;
		if (!g_localSeen) {
			g_lastUpdate = pd2::ConnectTime::Now();
			UpdatePeers(D2RL::InvalidPlayerHandle);
		}
		return;
	}
	UpdatePeers(player);
	WatchPlayer(player, g_noted, g_kept, g_shown, update);
}

// Under g_peerLock. The next watch pass drops the slot's item lists.
void Release(Peer& p) noexcept {
	p.pending = {};
	p.drop = {};
	p.page = 0;
	p.want = 0;
	p.open = false;
	p.reset = true;
	p.handle = net::InvalidPeerHandle;
}

// A new guest: free the slots of the guests that left.
void ForgetLeft(const D2RL::PluginContext* context, net::PeerHandle peer) noexcept {
	net::PeerHandle listed[MaxPeers] {};
	{
		std::lock_guard lock(g_peerLock);
		for (size_t i = 0; i < std::size(listed); ++i) {
			listed[i] = g_peers[i].handle;
			if (listed[i] == peer) return;
		}
	}
	pd2::peers::ForgetLeft(*g_network, context, g_channel, listed, [](net::PeerHandle left) noexcept {
		std::lock_guard lock(g_peerLock);
		for (Peer& p : g_peers) {
			if (p.handle == left) Release(p);
		}
	});
}

// A server without a local player gets no LocalPlayerReady: its first guest starts the watch (#4174). The loader can discard
// queued work without a word, so a later message starts a watch that has stood still.
void StartHostedWatch(const D2RL::PluginContext* context) noexcept {
	const uint64_t now = pd2::ConnectTime::Now();
	uint64_t last = g_lastUpdate.load();
	if (g_localSeen || (last && now - last < 5'000) || !g_lastUpdate.compare_exchange_strong(last, now)) return;
	g_threads->runOnGameThread(context, Update, reinterpret_cast<void*>(++g_generation));
}

// Tier zero means no base. Other tiers are one-based. Page 1 denotes a pending tab switch.
void OnHostMessage(const D2RL::PluginContext* context, net::ChannelHandle, net::PeerHandle peer, uint16_t id, const void* data,
                   uint32_t size, void*) noexcept {
	if (!data || peer == net::InvalidPeerHandle) return;
	if (id == MessageDeposit && size == sizeof(DepositRequest)) {
		++g_received;
		DepositRequest request;
		std::memcpy(&request, data, size);
		if (!request.id || (request.page != aff::MapsPage && request.page != aff::BossingPage) ||
		    request.x < 0 || request.x >= 10 || request.y < 0 || request.y >= 8) return;
		std::lock_guard lock(g_peerLock);
		for (Peer& p : g_peers) {
			if (p.handle == peer && p.page == request.page && p.want == request.base && !p.pending.id) {
				p.pending = request;
				break;
			}
		}
		return;
	}
	if (id != MessageTabOpen || size != 3) return;
	const auto* state = static_cast<const uint8_t*>(data);
	const uint32_t want = aff::BaseCode(state[1] - 1, state[2]);
	if (state[0] > 1 && state[0] != aff::MapsPage && state[0] != aff::BossingPage) return;
	if (state[1] == 0 ? state[2] != 0 : want == 0) return;
	ForgetLeft(context, peer);
	StartHostedWatch(context);
	std::lock_guard<std::mutex> lock(g_peerLock);
	Peer* slot = nullptr;
	for (Peer& p : g_peers) {
		if (p.handle.load() == peer) {
			slot = &p;
			break;
		}
		if (slot == nullptr && p.handle.load() == net::InvalidPeerHandle) {
			slot = &p;
		}
	}
	if (slot != nullptr) {
		if (slot->page != state[0] || slot->want != want) {
			slot->pending = {};
			++slot->view;
		}
		slot->page = state[0];
		slot->want = want;
		slot->open = state[0] != 0;
		slot->handle = peer;
	}
}

void OnClientMessage(const D2RL::PluginContext*, net::ChannelHandle, uint16_t id, const void* data, uint32_t size, void*) noexcept {
	uint32_t code;
	if (id != MessageGlow || !data || size != sizeof(code) || !g_connected.load()) return;
	std::memcpy(&code, data, sizeof(code));
	Glow(code);
}

void SendTabOpen(bool open) noexcept {
	if (g_network != nullptr && g_connected.load()) {
		const auto base = aff::BaseOf(g_want.load());
		const auto page = g_viewPage.load();
		const uint8_t value[] = {static_cast<uint8_t>(open && page ? page : open), static_cast<uint8_t>(base.tier + 1),
		                         static_cast<uint8_t>(base.tier < 0 ? 0 : base.index)};
		// Local connections can echo this state. UpdatePeers skips the local player.
		const net::Result sent = g_network->sendToHost(g_context, g_channel, MessageTabOpen, value, sizeof(value));
		g_tabDirty = sent != net::Result::Success && sent != net::Result::WrongRole;  // a host has no host to tell
		if (g_tabDirty && !g_sendLogged.exchange(true)) {
			plog::Info("affinity: the tab state was not sent to the host (result %u); retrying", static_cast<uint32_t>(sent));
		}
	}
}

void Connect(const D2RL::PluginContext* context, void*) noexcept {
	if (g_network == nullptr || g_channel == net::InvalidChannelHandle) {
		return;
	}
	const net::Result result = g_network->connectToHost(context, g_channel);
	if ((result == net::Result::Busy || result == net::Result::Unavailable) && g_connectTime.Left()) {
		g_threads->runOnUiThread(context, Connect, nullptr);  // a TCP client gets Busy until the host's transport packet arrives
	}
}

// The loader gives the client's own events a valid peer too (the host, 2), so the two sides are told apart by what they do:
// a remote peer's disconnect frees its slot (only the host has slots), and any Connected event sends the tab state.
void OnConnection(const D2RL::PluginContext* context, const net::ConnectionEvent* event, void*) noexcept {
	if (event->state == net::ConnectionState::Connected) {
		g_connected = true;
		SendTabOpen(g_open.load());
		return;
	}
	if (event->state == net::ConnectionState::Disconnected && event->peer != net::InvalidPeerHandle) {
		std::lock_guard<std::mutex> lock(g_peerLock);
		for (Peer& p : g_peers) {
			if (p.handle.load() == event->peer) {
				Release(p);
			}
		}
	}
	if (!g_connected && (event->state == net::ConnectionState::Disconnected ||
	                     (event->state == net::ConnectionState::Rejected && event->reason == net::RejectionReason::HostUnavailable))) {
		if (g_connectTime.Left()) {
			g_threads->runOnUiThread(context, Connect, nullptr);
		}
	} else if (event->state == net::ConnectionState::Disconnected) {
		g_connected = false;
	}
}

void __cdecl StartWatch(const D2RL::PluginContext* context, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
	g_localSeen = true;
	const uintptr_t generation = ++g_generation;
	g_stopped = false;
	{
		std::lock_guard<std::mutex> lock(g_peerLock);  // a new game: the host makes it before any client joins
		for (Peer& p : g_peers) {
			Release(p);
		}
	}
	g_connected = false;
	g_remoteGuest = false;
	g_connectTime.Start();
	Connect(context, nullptr);
	if (const auto queued = g_threads->runOnGameThread(context, Update, reinterpret_cast<void*>(generation));
	    queued != D2RL::Threads::Result::Success) {
		// SP and listen hosts connect to themselves. Only a remote guest lacks a game thread.
		g_remoteGuest = queued == D2RL::Threads::Result::Unavailable;
		plog::Info("affinity: no game thread (%u): routing runs in single player and on the host only", static_cast<uint32_t>(queued));
	}
}

}  // namespace detail

auto SendGuestDeposit(uint32_t id, uint32_t code, int32_t x, int32_t y) noexcept -> bool {
	const auto page = g_viewPage.load();
	if (!g_remoteGuest || !g_network || !g_connected || (page != aff::MapsPage && page != aff::BossingPage)) return false;
	const DepositRequest request {id, code, page, g_want.load(), x, y};
	if (g_network->sendToHost(g_context, g_channel, MessageDeposit, &request, sizeof(request)) != net::Result::Success) return false;
	++g_sent;
	return true;
}

}  // namespace stash_affinity
