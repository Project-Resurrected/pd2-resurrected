// Run both Ormus detours with the quest grant, corruption and ground sender replaced by probes.
#include "../core-events/maps/ormus_ring.cpp"

#include <cstdlib>
#include <cstring>

namespace {
alignas(8) uint8_t ringBytes[128]{}, otherBytes[128]{}, gameBytes[2]{}, closureBytes[32]{};
Unit* const ring = reinterpret_cast<Unit*>(ringBytes);
Unit* const other = reinterpret_cast<Unit*>(otherBytes);
Game* const session = reinterpret_cast<Game*>(gameBytes);
Game* const foreign = reinterpret_cast<Game*>(gameBytes + 1);
int grants = 0, attempts = 0, sends = 0, visible = 0;
bool succeed = true, corrupted = false;

void Check(bool ok, const char* reason) {
	if (!ok) {
		std::fprintf(stderr, "%s\n", reason);
		std::exit(1);
	}
}

uint32_t Code(Unit* item) noexcept {
	return item == ring ? D2RL::Items::MakeItemCode("rin") : D2RL::Items::MakeItemCode("amu");
}

void Send(Game* game, Unit* item) noexcept {
	++sends;
	if (game == session && item == ring && corrupted) {
		++visible;
	}
}

Unit* Grant(void*, void*) noexcept {
	++grants;
	BroadcastGroundItem(foreign, ring);
	BroadcastGroundItem(session, other);
	Check(!corrupted, "unrelated drops must pass through");
	BroadcastGroundItem(session, ring);
	return ring;
}
}  // namespace

bool CorruptItem(Game* game, Unit* item, bool desecrate) noexcept {
	Check(game == session && item == ring && !desecrate, "normal roll on the reward only");
	++attempts;
	corrupted = succeed;
	return succeed;
}

int main() {
	std::memcpy(closureBytes + ClosureGame, &session, sizeof(session));
	ringBytes[d2r::rva::UnitMode] = 3;
	d2r::sig::ItemCode.address = reinterpret_cast<uint64_t>(&Code);
	d2r::sig::ItemCode.state = sigscan::State::Ok;
	g_original = Grant;
	g_broadcast = Send;
	Check(OrmusRing(closureBytes, nullptr) == ring && grants == 1, "one original reward");
	Check(sends == 3 && visible == 1 && attempts == 1 && g_rings.load() == 1, "first send sees the roll");
	BroadcastGroundItem(session, ring);
	Check(sends == 4 && attempts == 1 && visible == 2, "dropping again preserves corruption");
	corrupted = succeed = false;
	Check(OrmusRing(closureBytes, nullptr) == ring && grants == 2, "failed roll preserves the grant");
	Check(sends == 7 && attempts == 2 && visible == 2 && g_rings.load() == 1, "no retry or lost send");
	g_original = [](void*, void*) noexcept -> Unit* { return nullptr; };
	Check(OrmusRing(closureBytes, nullptr) == nullptr && !g_pendingGrant, "failed grant clears scope");
	ringBytes[d2r::rva::UnitMode] = ItemModeStored;
	g_original = [](void*, void*) noexcept { return ring; };
	Check(OrmusRing(closureBytes, nullptr) == ring && attempts == 3 && sends == 7, "stored roll stays separate");
}
