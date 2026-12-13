#include "binds/stock_exchange.h"
#include <cstdio>

namespace {
using namespace inventory_lock::stock;
constexpr Click click {12, 2, 7, 640, 5, 5};
constexpr bool Lifecycle() {
	Gate g;
	g.Start(click, 10);
	const Challenge key {12, 40};
	if (!g.Begin(11, 40) || g.Advance(Phase::Offered, Phase::Queued, key, 12) ||
	    !g.Advance(Phase::Running, Phase::Offered, key, 13) ||
	    g.Advance(Phase::Offered, Phase::Queued, {12, 41}, 14) ||
	    !g.Advance(Phase::Offered, Phase::Queued, key, 15) ||
	    g.Advance(Phase::Offered, Phase::Queued, key, 16)) return false;
	if (g.Begin(17, 41) || g.phase != Phase::Idle) return false; // intervening RB+A
	g.Start(click, 20);
	if (g.Begin(21, 42)) return false;
	auto later = click;
	later.serial++;
	g.Start(later, 30);
	g.Stop(click.serial);
	if (!g.Begin(31, 43) || g.Advance(Phase::Running, Phase::Offered, key, 32)) return false;
	g.Stop(later.serial);
	if (g.Advance(Phase::Running, Phase::Offered, {13, 43}, 33)) return false;
	++later.serial;
	g.Start(later, 50);
	return !g.Begin(50 + Timeout, 44);
}
static_assert(Lifecycle());

bool Arrive(Bag& bag, uint32_t first, uint32_t n) {
	for (uint32_t i = 0; i < n; ++i) {
		const int pos = static_cast<int>(bag.n);
		if (!bag.Add({first + i, 640, pos % 10, pos / 10, 1})) return false;
	}
	return true;
}

bool ReplicatedPrefix() {
	constexpr Click c {21, 2, 7, 640, 56, 50};
	constexpr CountedOffer offer {{21, 91}, 50, 0};
	Inbox inbox {.awaiting = c.serial};
	Bag empty, bag;
	Reply reply {};
	if (!Arrive(bag, 100, 4) || !Delta(empty, bag, c, false, reply.arrivals) ||
	    inbox.Poll(c, 52, reply) != Progress::Wait) return false;
	inbox.Receive(&offer, sizeof(offer));
	inbox.Receive(&offer, sizeof(offer)); // exact retransmission
	// The former client would confirm this paid prefix and lose its only chance.
	if (!Paid(c, 52, reply.arrivals) || inbox.Poll(c, 52, reply) != Progress::Wait ||
	    reply.challenge.ticket || inbox.Poll(c, 6, reply) != Progress::Wait) return false;
	if (!Arrive(bag, 104, 46) || !Delta(empty, bag, c, false, reply.arrivals) ||
	    inbox.Poll(c, 7, reply) != Progress::Wait || inbox.Poll(c, -1, reply) != Progress::Wait ||
	    inbox.Poll(c, 6, reply) != Progress::Ready || reply.challenge != offer.key ||
	    inbox.Poll(c, 6, reply) != Progress::Reject) return false;
	Arrivals native;
	Plan plan;
	return Delta(empty, bag, c, true, native) && native == reply.arrivals &&
	       plan.Build(empty, bag, c.cls, false, 4) && plan.inputs == 50 && plan.outputs == 1 && plan.final[0] == 50;
}

bool OfferChecks() {
	constexpr CountedOffer good {{12, 40}, 5, 0};
	auto reject = [&](CountedOffer bad, uint32_t size) {
		Inbox inbox {.awaiting = click.serial};
		inbox.Receive(&bad, size);
		inbox.Receive(&good, sizeof(good));
		Reply reply {};
		reply.arrivals.count = 5;
		return inbox.Poll(click, 0, reply) == Progress::Reject && !reply.challenge.ticket;
	};
	if (!reject(good, sizeof(Challenge)) || !reject(good, sizeof(good) + 1) ||
	    !reject({{11, 40}, 5, 0}, sizeof(good)) || !reject({{12, 0}, 5, 0}, sizeof(good)) ||
	    !reject({good.key, 0, 0}, sizeof(good)) || !reject({good.key, 51, 0}, sizeof(good)) ||
	    !reject({good.key, 6, 0}, sizeof(good)) || !reject({good.key, 5, 1}, sizeof(good))) return false;
	for (auto conflict : {CountedOffer {{12, 41}, 5, 0}, CountedOffer {good.key, 4, 0}}) {
		Inbox inbox {.awaiting = click.serial};
		inbox.Receive(&good, sizeof(good));
		inbox.Receive(&conflict, sizeof(conflict));
		Reply reply {};
		reply.arrivals.count = 5;
		if (inbox.Poll(click, 0, reply) != Progress::Reject) return false;
	}
	constexpr CountedOffer partial {good.key, 4, 0};
	for (bool extraItem : {true, false}) {
		Inbox inbox {.awaiting = click.serial};
		inbox.Receive(&partial, sizeof(partial));
		Reply reply {};
		reply.arrivals.count = extraItem ? 5 : 4;
		if (inbox.Poll(click, extraItem ? 1 : 0, reply) != Progress::Reject) return false;
		reply.arrivals.count = 4;
		if (inbox.Poll(click, 1, reply) != Progress::Reject) return false;
	}
	return true;
}

bool Regression(uint32_t oldId, uint32_t first, uint32_t count) {
	auto c = click;
	c.bank = count == 50 ? 60 : 5;
	c.wanted = count;
	Bag before;
	if (oldId) before.Add({oldId, 640, 0, 0, 3});
	auto after = before;
	if (!Arrive(after, first, count)) return false;
	Arrivals ids;
	if (!Delta(before, after, c, true, ids) || ids.count != count || ids.ids[0] != first ||
	    ids.ids[count - 1] != first + count - 1 || !Paid(c, c.bank - count, ids) ||
	    Paid(c, c.bank, ids) || Paid(c, -1, ids)) return false;
	auto reordered = after;
	std::swap(reordered.cells[0], reordered.cells[after.n - 1]);
	Arrivals mirrored;
	if (!Delta(before, reordered, c, false, mirrored) || mirrored != ids || !after.Same(reordered)) return false;
	if (oldId && Delta(Bag {}, after, c, true, mirrored)) return false; // v1 false empty baseline
	Plan plan;
	if (!plan.Build(before, after, 640, false, 4)) return false;
	if (count == 50 && (ids.ids[49] != first + 49 || plan.final[0] != 50 || plan.final[48] != 3 ||
	                    plan.inputs != 51 || plan.outputs != 2)) return false;
	if (count == 5 && plan.final[0] != (oldId ? 8 : 5)) return false;
	if (count == 50 && plan.Build(before, after, 640, true, 4)) return false;
	return true;
}

bool Conflicts() {
	Bag before;
	before.Add({8, 640, 0, 0, 3});
	Bag bag = before;
	Arrivals ids;
	if (!Delta(before, bag, click, true, ids) || Paid(click, 5, ids)) return false; // full bag
	if (!Arrive(bag, 9, 2) || !Delta(before, bag, click, true, ids) || !Paid(click, 3, ids)) return false;
	if (!Arrive(bag, 11, 1) || !Delta(before, bag, click, true, ids) || Paid(click, 3, ids)) return false;
	for (auto bad : {Cell {7, 640, 3, 0, 1}, Cell {11, 641, 3, 0, 1}, Cell {11, 640, 3, 0, 0}, Cell {11, 640, 3, 0, 2}}) {
		bag.cells[3] = bad;
		if (Delta(before, bag, click, true, ids)) return false;
	}
	bag = before;
	bag.cells[0].quantity = 8;
	if (Delta(before, bag, click, true, ids) || before.Same(bag)) return false;
	for (uint32_t id : {0x3cU, 0xa0U, 0xc0U}) {
		bag = before;
		bag.cells[0].quantity = 50;
		bag.Add({id, 640, 1, 0, 3});
		if (Delta(before, bag, click, true, ids)) return false; // host has already merged
	}
	bag = before;
	bag.cells[0].quantity = 0;
	Arrive(bag, 12, 2);
	Plan plan;
	return !plan.Build(before, bag, 640, false, 4);
}

bool FourFree() {
	constexpr Click c {14, 2, 0x3d, 640, 60, 50};
	Bag old;
	old.Add({0x3f, 640, 0, 0, 3});
	for (int i = 1; i < 76; ++i)
		if (!old.Add({1000U + static_cast<uint32_t>(i), 12, i % 10, i / 10, 0})) return false;
	auto full = old;
	if (!Arrive(full, 0x8c, 4) || full.n != 80) return false;
	Arrivals delta;
	Plan plan;
	if (!Delta(old, full, c, true, delta) || delta.count != 4 || delta.ids[0] != 0x8c || delta.ids[3] != 0x8f ||
	    !Paid(c, 56, delta) || Paid(c, 10, delta) || !plan.Build(old, full, 640, false, 4) ||
	    plan.inputs != 5 || plan.outputs != 1 || plan.final[0] != 7) return false;
	const CountedOffer offer {{c.serial, 92}, delta.count, 0};
	Inbox inbox {.awaiting = c.serial};
	inbox.Receive(&offer, sizeof(offer));
	Reply reply {};
	if (!Delta(old, full, c, false, reply.arrivals) || inbox.Poll(c, 56, reply) != Progress::Ready ||
	    reply.challenge != offer.key || reply.arrivals != delta) return false;
	return !plan.Build(old, full, 640, true, 4) && Delta(full, full, c, true, delta) && !Paid(c, 60, delta);
}

// #2131: pad RB+A arms five from a larger bank and merges them like a mouse take.
static_assert(Click {1, 2, 7, 640, 60, 5}.Valid() && Click {1, 2, 7, 640, 3, 3}.Valid() &&
              !Click {1, 2, 7, 640, 60, 0}.Valid() && !Click {1, 2, 7, 640, 3, 5}.Valid() &&
              !Click {1, 2, 7, 640, 60, 51}.Valid());
bool PadFive() {
	constexpr Click c {30, 2, 7, 640, 60, 5};
	Bag before;
	before.Add({8, 640, 0, 0, 3});
	auto after = before;
	Arrivals ids;
	Plan plan;
	if (!Arrive(after, 9, 5) || !Delta(before, after, c, true, ids) || ids.count != 5 || !Paid(c, 55, ids) ||
	    Paid(c, 60, ids) || !plan.Build(before, after, 640, false, 4) || plan.final[0] != 8) return false;
	return !Arrive(after, 14, 1) || !Delta(before, after, c, true, ids);  // a sixth arrival is not this take
}

Bag sdkBag;
int calls;
bool refuse, badDetails, valid;
bool Atomic() {
	Bag before;
	before.Add({8, 640, 0, 0, 3});
	const auto make = [&]() { auto b = before; Arrive(b, 9, 5); return b; };
	const auto after = make();
	sdkBag = after;
	D2RL::InventoryService invService {};
	invService.getCursorItem = [](const D2RL::PluginContext*, D2RL::PlayerHandle, D2RL::ItemHandle*) noexcept {
		return inv::Result::NotFound;
	};
	invService.forEachInventoryItem = [](const D2RL::PluginContext* ctx, D2RL::PlayerHandle, const inv::ItemFilter*,
	                                       inv::ItemCallback fn, void* arg) noexcept {
		for (unsigned i = 0; i < sdkBag.n; ++i) {
			const Cell& e = sdkBag.cells[i];
			Info item {.structSize = it::ItemInfoSize, .handle = e.id, .code = it::MakeItemCode("r01"),
			    .classId = e.cls, .runtimeId = e.id, .container = it::ItemContainer::Inventory,
			    .x = e.x, .y = e.y, .quality = it::Quality::Normal, .itemLevel = 1, .quantity = e.quantity};
			if (fn(ctx, &item, arg) == inv::IterationAction::Stop) break;
		}
		return inv::Result::Success;
	};
	D2RL::ItemService items {};
	items.getItemDetails = [](const D2RL::PluginContext*, D2RL::ItemHandle, it::ItemDetails* d, it::ItemStatValue*, uint32_t) noexcept {
		d->statCount = badDetails ? 1 : 0;
		return it::Result::Success;
	};
	items.executeTransaction = [](const D2RL::PluginContext*, const it::Transaction* tx, it::TransactionResult*) noexcept {
		++calls;
		valid = tx->player == 21 && tx->inputCount == 6 && tx->outputCount == 1 && tx->outputs->quantity == 8 &&
		        tx->outputs->destination.placement == it::Placement::Exact && !tx->outputs->destination.x &&
		        !tx->outputs->destination.y && tx->outputs->destination.container == it::ItemContainer::Inventory;
		for (uint32_t i = 0; i < tx->inputCount; ++i)
			valid &= tx->inputs[i].item == i + 8 && tx->inputs[i].quantity == (i ? 1U : 3U);
		return refuse ? it::Result::Conflict : it::Result::Success;
	};
	const auto run = [&]() { return Exchange(nullptr, &items, &invService, 21, before, after, 640, false, 4); };
	sdkBag.cells[0].quantity = 1;
	if (run() || calls) return false;
	sdkBag = after;
	badDetails = true;
	if (run() || calls) return false;
	badDetails = false;
	refuse = true;
	if (run() || !valid || calls != 1) return false;
	refuse = false;
	return run() && valid && calls == 2;
}
}
int main() {
	return Regression(8, 9, 5) && Regression(9, 0x10, 5) && Regression(9, 0x15, 5) &&
	       Regression(8, 0xe, 5) && Regression(0, 0x18, 5) && Regression(0xb, 0x3f, 50) &&
	       Regression(0xa, 0xb, 50) && FourFree() && Conflicts() && Atomic() &&
	       ReplicatedPrefix() && OfferChecks() && PadFive() ? 0 : 1;
}
