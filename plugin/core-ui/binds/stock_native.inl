// Inside inventory_lock's stock_impl. On this loader an SDK inventory
// enumeration in the command wrapper can succeed with an empty bag for a
// guest carrying a stack. Use the native sender synchronously on both sides
// of callNext. The scheduled callback requires both native and SDK views.
struct Receipt {
	uint64_t session, gameKey, peer;
	uint32_t client, unit, proxy;
	uint16_t gameId;
	Bag before, after;
	Arrivals added;
};

auto Player(Game* game, uint32_t id) noexcept -> Unit* {
	return d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 0, id);
}
void* InventoryOf(void* unit) noexcept {
	if (!unit || d2r::At<int32_t>(unit, d2r::rva::UnitType) != 0) return nullptr;
	auto* inv = d2r::Engine<void* (*)(void*, const char*, int) noexcept>(d2r::sig::UnitInventory)(unit, __FILE__, __LINE__);
	return inv && d2r::At<uint32_t>(inv, 0) == 0x1020304 ? inv : nullptr;
}
void* Resolve(const Receipt& r, const d2r::HostGame& game, uint64_t version) noexcept {
	if (!game.game || !r.gameKey || game.key != r.gameKey || !r.session || r.session != HostSession() ||
	    r.session != g_guestSession || g_guests.Version(r.peer) != version || g_localId.load() == r.unit) return nullptr;
	auto* sender = Sender(game.game, r.client);
	if (!sender || d2r::At<uint32_t>(sender, d2r::rva::UnitIdField) != r.unit ||
	    Player(game.game, r.unit) != sender) return nullptr;
	return InventoryOf(sender);
}
int Bank(void* item, uint32_t id, uint32_t cls) noexcept {
	if (!item || d2r::At<int32_t>(item, d2r::rva::UnitType) != 4 || d2r::At<uint32_t>(item, d2r::rva::UnitIdField) != id ||
	    d2r::At<uint32_t>(item, d2r::rva::UnitClassId) != cls) return -1;
	const auto* data = d2r::At<const uint8_t*>(item, d2r::rva::UnitData);
	return data ? data[0x9c] : -1; // Advanced stash count byte. Stat 70 can stay at 5 even for 60 -> 10.
}
Unit* First(void* inv) noexcept {
	return d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::InventoryFirstItem)(inv);
}
Unit* Next(Unit* item) noexcept {
	return d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::InventoryNextItem)(item);
}

// As SharedPageOf and D2R's own stock handler: a live advanced node,
// its proxy's inventory owner, and the slot in that inventory must agree.
int Balance(Game* game, void* inventory, const Receipt& r, const Click& click) noexcept {
	unsigned left = 256;
	for (auto* node = d2r::At<const uint8_t*>(inventory, 0x68); node && left; --left, node = d2r::At<const uint8_t*>(node, 0x10)) {
		if (d2r::At<uint32_t>(node, 0) != r.proxy) continue;
		if (node[8] || !node[9] || !node[10]) return -1;
		auto* proxy = InventoryOf(Player(game, r.proxy));
		if (!proxy || d2r::At<uint32_t>(proxy, 0x48) != r.unit) return -1;
		const auto* target = UnitOf(game, click.slot);
		unsigned budget = 512;
		for (auto* slot = First(proxy); slot && budget; --budget, slot = Next(slot)) {
			if (d2r::At<int32_t>(slot, d2r::rva::UnitType) != 4) return -1;
			if (slot == target) return Bank(slot, click.slot, click.cls);
		}
		break;
	}
	return -1;
}

bool Walk(Game* game, void* inventory, Bag& bag) noexcept {
	unsigned visited = 0;
	for (auto* item = First(inventory); item; item = Next(item)) {
		if (++visited > 512 || d2r::At<int32_t>(item, d2r::rva::UnitType) != 4 ||
		    !d2r::At<void*>(item, d2r::rva::UnitData)) return false;
		if (d2r::At<int32_t>(item, d2r::rva::UnitMode) != 0 ||
		    d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage)(item) != 0) continue;
		const uint32_t id = d2r::At<uint32_t>(item, d2r::rva::UnitIdField);
		if (UnitOf(game, id) != item || !d2r::At<void*>(item, d2r::rva::UnitPath)) return false;
		const uint32_t xy = d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::UnitPackedXY)(item);
		const auto qty = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(item, 70, 0);
		if (!bag.Add({id, d2r::At<uint32_t>(item, d2r::rva::UnitClassId),
		              static_cast<int>(xy & 0xffff), static_cast<int>(xy >> 16), qty})) return false;
	}
	return true;
}
