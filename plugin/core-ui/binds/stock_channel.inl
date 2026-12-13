// #2191. Share the verified lock channel's peer mapping and lifecycle.
// The native command alone cannot distinguish mouse take-five from RB+A.
namespace stock_impl {
using namespace stock;
#include "stock_native.inl"

const D2RL::InventoryService* inventoryService {};
const D2RL::ItemService* itemService {};
bool enabled = false;
struct Pending {
	uint64_t peer, session, generation;
	Gate gate;
	Receipt receipt;
};
std::array<Pending, 8> pending {};
std::mutex guard;
std::atomic<uint64_t> generation {};
uintptr_t nextTicket = 0; // game thread only, never recycled on game leave
uint64_t nextClick = 0;   // UI thread only
struct Mouse {
	uint64_t session, view, started;
	Click click;
	Bag before;
};
Mouse mouse {};
Challenge offer {};
uint64_t awaiting = 0;

void Reset(uint64_t peer = 0) noexcept {
	std::lock_guard lock(guard);
	for (auto& p : pending) if (!peer || p.peer == peer) p = {};
	offer = {};
	awaiting = 0;
}

void Apply(const D2RL::PluginContext* ctx, void* token) noexcept {
	const auto ticket = reinterpret_cast<uintptr_t>(token);
	Pending job {};
	{
		std::lock_guard lock(guard);
		for (auto& p : pending) {
			if (!ticket || p.gate.ticket != ticket || p.gate.phase != Phase::Queued) continue;
			job = p;
			p.gate.phase = Phase::Idle;
			break;
		}
	}
	const auto& r = job.receipt;
	const auto& click = job.gate.click;
	if (!job.peer || job.generation != generation.load() || !job.gate.Live(GetTickCount64())) return;
	D2RL::PlayerHandle player {};
	if (g_network->getPeerPlayer(ctx, g_channel, job.peer, &player) != net::Result::Success ||
	    g_guests.PeerFor(player) != job.peer) return;
	const auto game = d2r::FindHostGame();
	void* inv = Resolve(r, game, click.lock);
	Bag current;
	if (!inv || !Paid(click, Balance(game.game, inv, r, click), r.added) ||
	    !Walk(game.game, inv, current) || !r.after.Same(current)) return;
	Exchange(ctx, itemService, inventoryService, player, r.before, current, click.cls,
	         g_guests.Contains(player), d2r::CharmFirstRow);
}

void HostMessage(uint64_t peer, uint16_t message, const void* data, uint32_t size) noexcept {
	if (!enabled || !peer || !data) return;
	const auto session = g_session.load();
	if (!session) return;
	uintptr_t ticket = 0;
	{
		std::lock_guard lock(guard);
		Pending* found = nullptr;
		for (auto& p : pending) {
			if (p.peer == peer) { found = &p; break; }
			if (!p.peer) found = &p;
		}
		if (!found) return;
		auto& p = *found;
		if (message == Arm && size == sizeof(Click)) {
			Click c;
			std::memcpy(&c, data, size);
			if (!c.Valid()) return;
			if (!p.peer || p.session != session) p = {.peer = peer, .session = session};
			if (c.serial <= p.gate.click.serial) return;
			p.generation = generation.load();
			p.gate.Start(c, GetTickCount64());
			return;
		}
		if (p.peer != peer || p.session != session) return;
		if (message == Cancel && size == sizeof(uint64_t)) {
			uint64_t serial;
			std::memcpy(&serial, data, size);
			p.gate.Stop(serial);
		} else if (message == Confirm && size == sizeof(Reply)) {
			Reply reply;
			std::memcpy(&reply, data, size);
			if (!p.gate.Advance(Phase::Offered, Phase::Queued, reply.challenge, GetTickCount64())) return;
			if (reply.reserved || reply.arrivals != p.receipt.added) { p.gate.phase = Phase::Idle; return; }
			ticket = p.gate.ticket;
		}
	}
	if (ticket) g_threads->runOnGameThread(g_context, Apply, reinterpret_cast<void*>(ticket));
}

// Never wait in a command wrapper. A contended capture invalidates pending
// confirmations, even if this was an unrelated or controller stock command.
auto Command(const D2RL::PluginContext* ctx, const net::ClientCommandRequest* req, void*) noexcept
    -> net::ClientCommandOutcome {
	const auto pass = [&]() noexcept {
		req->callNext(req);
		return net::ClientCommandOutcome::PassThrough;
	};
	const auto peer = g_guests.PeerFor(req->player);
	if (!peer) return pass();
	Click click {};
	Challenge key {};
	{
		std::unique_lock lock(guard, std::try_to_lock);
		if (!lock) ++generation;
		else for (auto& p : pending) {
			if (p.peer != peer || p.session != g_session.load() || p.generation != generation.load()) continue;
			if (p.gate.Begin(GetTickCount64(), ++nextTicket)) {
				click = p.gate.click;
				key = {click.serial, nextTicket};
			}
			break;
		}
	}
	const auto* bytes = req->bytes;
	if (!key.ticket || !bytes || req->size != 25 || req->clientId == net::InvalidClientCommandClientId ||
	    bytes[0] != 0x63 || ReadU32(bytes + 1) != 2 || ReadU32(bytes + 5) != click.slot ||
	    ReadU32(bytes + 13) != 1 || ReadU32(bytes + 17) != click.wanted || ReadU32(bytes + 21)) return pass();
	const auto game = d2r::FindHostGame();
	void* sender = game.game ? Sender(game.game, req->clientId) : nullptr;
	if (!sender) return pass();
	Receipt r {g_session.load(), game.key, peer, req->clientId,
	           d2r::At<uint32_t>(sender, d2r::rva::UnitIdField), ReadU32(bytes + 9)};
	auto* inv = Resolve(r, game, click.lock);
	if (!inv || Balance(game.game, inv, r, click) != static_cast<int>(click.bank) || !Walk(game.game, inv, r.before))
		return pass();
	const auto result = req->callNext(req);
	const auto after = d2r::FindHostGame();
	if (result || after.game != game.game || Resolve(r, after, click.lock) != inv || Sender(after.game, r.client) != sender ||
	    g_guests.PeerFor(req->player) != peer || !Walk(after.game, inv, r.after) ||
	    !Delta(r.before, r.after, click, true, r.added) || !Paid(click, Balance(after.game, inv, r, click), r.added))
		return net::ClientCommandOutcome::PassThrough;
	bool send = false;
	{
		std::unique_lock lock(guard, std::try_to_lock);
		if (lock) for (auto& p : pending) {
			if (p.peer == peer && p.session == r.session && p.generation == generation.load() &&
			    p.gate.Advance(Phase::Running, Phase::Offered, key, GetTickCount64())) {
				p.receipt = r;
				send = true;
				break;
			}
		}
	}
	if (send) g_network->sendToClient(ctx, g_channel, peer, Offer, &key, sizeof(key));
	return net::ClientCommandOutcome::PassThrough;
}

void ClientMessage(const void* data, uint32_t size) noexcept {
	if (!data || size != sizeof(Challenge)) return;
	Challenge key;
	std::memcpy(&key, data, size);
	std::lock_guard lock(guard);
	if (key.serial && key.serial == awaiting && key.ticket && !offer.ticket) offer = key;
}
void Interrupt() noexcept {
	if (!mouse.click.serial) return;
	const auto serial = mouse.click.serial;
	const bool current = mouse.session && mouse.session == g_session.load();
	mouse = {};
	{
		std::lock_guard lock(guard);
		awaiting = 0;
		offer = {};
	}
	if (current) g_network->sendToHost(g_context, g_channel, Cancel, &serial, sizeof(serial));
}
void Begin(D2RL::PlayerHandle player, void* slot, uint32_t wanted) noexcept {
	const auto view = stash_tabs::StockView();
	const auto session = g_session.load();
	if (!enabled || !view || !session || !slot || g_update != g_acknowledged.load()) return;
	const auto id = d2r::At<uint32_t>(slot, d2r::rva::UnitIdField);
	const auto cls = d2r::At<uint32_t>(slot, d2r::rva::UnitClassId);
	const Click click {++nextClick, g_update, id, cls, static_cast<uint32_t>(Bank(slot, id, cls)), wanted};
	Inventory before {};
	if (!click.Valid() || !before.Read(g_context, inventoryService, player)) return;
	mouse = {session, view, GetTickCount64(), click, before.bag};
	{
		std::lock_guard lock(guard);
		awaiting = click.serial;
		offer = {};
	}
	if (g_network->sendToHost(g_context, g_channel, Arm, &click, sizeof(click)) != net::Result::Success) Interrupt();
}
void Tick() noexcept {
	const auto& click = mouse.click;
	if (!click.serial) return;
	if (!g_remote || mouse.session != g_session.load() || mouse.view != stash_tabs::StockView() ||
	    click.lock != g_update || g_acknowledged.load() != click.lock || GetTickCount64() - mouse.started >= Timeout)
		return Interrupt();
	Challenge key;
	{
		std::lock_guard lock(guard);
		key = offer;
	}
	Inventory now {};
	D2RL::PlayerHandle player {};
	Reply reply {.challenge = key};
	if (inventoryService->getLocalPlayer(g_context, &player) != inv::Result::Success ||
	    !now.Read(g_context, inventoryService, player) || !Delta(mouse.before, now.bag, click, false, reply.arrivals))
		return Interrupt();
	if (!key.ticket || key.serial != click.serial) return;
	auto* slot = d2r::Engine<void* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ClientFindUnit)(click.slot, 4);
	if (!Paid(click, Bank(slot, click.slot, click.cls), reply.arrivals)) return;
	g_network->sendToHost(g_context, g_channel, Confirm, &reply, sizeof(reply));
	mouse = {};
}
} // namespace stock_impl
