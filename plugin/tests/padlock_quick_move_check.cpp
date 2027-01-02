// The closed padlock and D2R's own quick-move (#3877): Ctrl+click, or the pad's, sends 0x54 to the player's stash or Cube and 0x55 to
// a shared stash page. A charm in the charm rows must stay put for the local player and for a TCP/IP guest. No game.
#include "../core-ui/inventory_lock.cpp"

#include <cstdio>

namespace {
uint32_t resent = 0, guestResent = 0;
}

namespace stash_affinity {
uint32_t ViewPage() noexcept { return 0; }
uint32_t WantedBase() noexcept { return 0; }
bool StackOnto(uint32_t, uint32_t) noexcept { return false; }
bool Resend(uint32_t id) noexcept { resent = id; return true; }
bool TakeOut(uint32_t) noexcept { return false; }
void RefreshGuest(D2RL::PlayerHandle, const GuestWithdrawal&) noexcept {}
void WithdrawGuest(D2RL::PlayerHandle, const GuestWithdrawal&) noexcept {}
bool StackGuest(D2RL::PlayerHandle, uint32_t, uint32_t, uint32_t) noexcept { return false; }
bool RefuseGuestPut(D2RL::PlayerHandle, uint32_t, uint32_t, uint32_t) noexcept { return false; }
bool RefuseGuestDeposit(D2RL::PlayerHandle, uint32_t id, uint32_t cell, uint32_t grid) noexcept {
	guestResent = grid == 0 && cell == 0x40001 ? id : 0;  // the source as both messages below name it
	return true;
}
}
uint64_t stash_tabs::StockView() noexcept { return 0; }

namespace {

using namespace inventory_lock;
constexpr uint32_t ItemId = 7, HostUnit = 1, GuestUnit = 2;
constexpr D2RL::PlayerHandle GuestPlayer = 22;
alignas(8) uint8_t game[0x1000] {}, item[0x400] {}, players[3][0x400] {}, clients[3][0x1000] {};
bool charm = true, native = false;
uint32_t row = 4;
int failures = 0, said[3] {};
int32_t frame = 1000, wait = 75;  // the game's frame, and how long a player takes from one move to the next
constexpr int32_t Warlock = 7, Sorceress = 1;

void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	failures += ok ? 0 : 1;
}

template <class Fn>
void Bind(sigscan::Entry& entry, Fn* fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

template <class T>
void Put(uint8_t* at, size_t offset, T value) { std::memcpy(at + offset, &value, sizeof value); }

// The command as the loader hands it on: to our wrapper when its opcode is one of ours, else to D2R. True when D2R runs it
template <size_t N>
auto Runs(const uint8_t (&bytes)[N], uint32_t sender) -> bool {
	native = false;
	resent = guestResent = 0;
	Put(game, d2r::rva::GameFrame, frame += wait);
	if (std::find(std::begin(Opcodes), std::end(Opcodes), bytes[0]) == std::end(Opcodes)) return true;
	const net::ClientCommandRequest request {.structSize = sizeof request, .opcode = bytes[0], .clientId = sender, .size = N,
	    .player = sender == GuestUnit ? GuestPlayer : D2RL::PlayerHandle {21}, .bytes = bytes,
	    .callNext = [](const net::ClientCommandRequest*) noexcept -> int64_t { native = true; return 0; }};
	OnCommand(nullptr, &request, nullptr);
	return native;
}

// item 7 out of inventory cell 1,4 (row 5): into the player's stash or Cube, into a shared page (owner 0x31)
constexpr uint8_t ToStash[] = {0x54, 7, 0, 0, 0, 0, 0, 0, 0, 1, 0, 4, 0, 4, 0, 0, 0, 2, 0, 3, 0};
constexpr uint8_t ToCube[] = {0x54, 7, 0, 0, 0, 0, 0, 0, 0, 1, 0, 4, 0, 3, 0, 0, 0, 2, 0, 3, 0};
constexpr uint8_t ToShared[] = {0x55, 7, 0, 0, 0, 0x31, 0, 0, 0, 0, 0, 0, 0, 1, 0, 4, 0, 4, 0, 0, 0, 2, 0, 3, 0, 0, 0, 0, 0};

}  // namespace

int main() {
	Put(game, d2r::rva::GameIdField, uint16_t {1});
	for (const uint32_t unit : {HostUnit, GuestUnit}) {
		Put(clients[unit], 0, unit);
		Put(players[unit], d2r::rva::UnitIdField, unit);
	}
	Put(game, d2r::rva::GameClients, &clients[HostUnit][0]);
	Put(clients[HostUnit], d2r::rva::ClientNext, &clients[GuestUnit][0]);
	Bind(d2r::sig::GameKey, +[](uint16_t n) noexcept -> uint64_t { return n; });
	Bind(d2r::sig::GameById, +[](uint64_t key) noexcept -> d2r::Game* { return key == 1 ? reinterpret_cast<d2r::Game*>(game) : nullptr; });
	Bind(d2r::sig::ClientUnit, +[](void* client, int32_t) noexcept -> void* { return players[d2r::At<uint32_t>(client, 0)]; });
	Bind(d2r::sig::FindUnit, +[](d2r::Game*, int32_t type, uint32_t id) noexcept -> d2r::Unit* {
		return type == 4 && id == ItemId ? reinterpret_cast<d2r::Unit*>(item) : nullptr;  // stored: unit mode 0
	});
	Bind(d2r::sig::ItemPage, +[](d2r::Unit*) noexcept -> uint8_t { return 0; });
	Bind(d2r::sig::UnitPackedXY, +[](d2r::Unit*) noexcept -> uint32_t { return row << 16 | 1; });
	Bind(d2r::sig::ItemIsType, +[](d2r::Unit*, int32_t type) noexcept -> int32_t { return charm && type == d2r::rva::ItemTypeCharm; });
	Bind(d2r::sig::UnitInventory, +[](d2r::Unit*, const char*, int) noexcept -> void* { return nullptr; });

	Put(players[HostUnit], d2r::rva::UnitClassId, Warlock);
	Put(players[GuestUnit], d2r::rva::UnitClassId, Sorceress);
	Bind(d2r::sig::PlayerClient, +[](d2r::Unit* unit) noexcept -> void* { return clients[d2r::At<uint32_t>(unit, d2r::rva::UnitIdField)]; });
	Bind(d2r::sig::SoundPacket, +[](d2r::Unit* unit, void* client) noexcept {  // packet 0x2c, to one client
		const uint32_t id = d2r::At<uint32_t>(unit, d2r::rva::UnitIdField);
		const int32_t line = id == HostUnit ? 4770 : 3268;  // sounds.txt warlock_needkey_2, sorceress_needkey_2
		++(client == clients[id] && d2r::At<uint16_t>(unit, pd2::UnitMessage) == line ? said[id] : failures);
	});

	g_localId = HostUnit;
	g_locked = true;
	Check(!Runs(ToStash, HostUnit) && resent == ItemId, "locked: a charm in row 5 stays out of the personal stash and is sent again");
	Check(!Runs(ToCube, HostUnit) && resent == ItemId, "locked: nor does it go to the Cube");
	Check(!Runs(ToShared, HostUnit) && resent == ItemId, "locked: nor to a shared stash page");
	Check(said[HostUnit] == 3 && said[GuestUnit] == 0, "the host alone hears \"it's locked\" on each refused move");
	Check(d2r::At<uint16_t>(players[HostUnit], pd2::UnitMessage) == 0, "no message is left waiting on the player");
	wait = 20;
	Runs(ToStash, HostUnit), Runs(ToStash, HostUnit), Runs(ToStash, HostUnit);
	Check(said[HostUnit] == 3, "fast clicks: not again within 75 frames of the last one");
	Runs(ToStash, HostUnit);
	Check(said[HostUnit] == 4, "and then again");
	frame = 0;
	Runs(ToStash, HostUnit);
	Check(said[HostUnit] == 5, "a new game starts anew");
	wait = 75;
	charm = false;
	Check(Runs(ToStash, HostUnit) && Runs(ToShared, HostUnit), "locked: an item that is no charm goes");
	charm = true;
	row = 3;
	Check(Runs(ToStash, HostUnit) && Runs(ToShared, HostUnit), "locked: a charm in row 4, where charms do not count, goes");
	row = 4;
	Check(Runs(ToStash, GuestUnit) && Runs(ToShared, GuestUnit), "the host's lock is not the guest's");
	g_locked = false;
	Check(Runs(ToStash, HostUnit) && Runs(ToShared, HostUnit) && resent == 0, "unlocked: a charm goes");
	g_guests.Set(1, GuestPlayer, 3);
	Check(!Runs(ToStash, GuestUnit) && guestResent == ItemId && resent == 0, "a guest's lock: its charm stays and is sent to it again");
	Check(!Runs(ToShared, GuestUnit) && guestResent == ItemId && resent == 0, "a guest's lock: nor to a shared stash page");
	Check(said[HostUnit] == 5 && said[GuestUnit] == 2, "a guest alone hears it for its own moves, and no one on a move that goes");
	std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
