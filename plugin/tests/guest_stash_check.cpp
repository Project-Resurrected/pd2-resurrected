#include "../core-ui/binds/guest_stash.cpp"

namespace {
using guest_stash::Container;
using guest_stash::Ordinary;
constexpr auto Cap = D2RL::Items::MakeItemCode('c', 'a', 'p', ' ');
static_assert(Ordinary(Container::Inventory, Cap, 0) && Ordinary(Container::SharedStash, Cap, 0));
static_assert(!Ordinary(Container::Cube, Cap, 0) && !Ordinary(Container::CustomPage, Cap, 0));
static_assert(!Ordinary(Container::Inventory, Cap, pd2::affinity::MapsPage));
static_assert(!Ordinary(Container::SharedStash, Cap, pd2::affinity::BossingPage));
static_assert(!Ordinary(Container::Inventory, pd2::affinity::Code("imma"), 0));
static_assert(!Ordinary(Container::Inventory, pd2::affinity::Code("ubtm"), 0));
int widget, item, order, moves, destination;
constexpr uint64_t Cell = 0x0000000700000003ULL;
bool take, tab, put;
uint8_t Withdraw(void* unit) { order = unit == &item ? 1 : -1; return take; }
uint8_t Special(void* unit) { order = unit == &item && order == 1 ? 2 : -1; return tab; }
uint8_t Deposit(void* unit) { order = unit == &item && order == 2 ? 3 : -1; return put; }
void Move(void* grid, uint64_t* cell, uint8_t dest) {
	++moves;
	destination = grid == &widget && cell && *cell == Cell ? dest : -2;
}
bool Check(Container source, bool withdraw, bool special, bool deposit, int checks, int dest) {
	order = moves = 0;
	destination = -1;
	take = withdraw;
	tab = special;
	put = deposit;
	guest_stash::Dispatch(source, &widget, Cell, &item, Withdraw, Special, Deposit, Move);
	return order == checks && moves == (dest >= 0 ? 1 : 0) && destination == dest;
}
}  // namespace

namespace guest_stash {
bool Preflight() {
	static int player, shared;
	static void* owner = &player;
	static bool room, held;
	void* vtable[28] {};
	void** table = vtable;
	vtable[25] = reinterpret_cast<void*>(+[](void*, uint64_t* cell) -> void* { return *cell == Cell ? &item : nullptr; });
	grid.move = [](void*, uint64_t* cell, uint8_t dest) { ++moves; destination = *cell == Cell ? dest : -1; };
	vtable[27] = reinterpret_cast<void*>(grid.move);
	grid.enabled = grid.sharedOwner = [](void*) -> uint8_t { return 1; };
	grid.owner = [](void*) -> void* { return &player; };
	grid.playerId = []() -> uint32_t { return 1; };
	grid.player = [](uint32_t) -> void* { return &player; };
	grid.mode = [] { return 0; };
	grid.inventory = [](void* p, const char*, int) { return p; };
	grid.cursor = [](void*) -> void* { return held ? &item : nullptr; };
	grid.blocked = [](void*) { return 0; };
	grid.canInteract = []() -> uint8_t { return 1; };
	grid.otherTarget = [](uint32_t*) -> uint8_t { return 0; };
	grid.selected = [](uint8_t) { return owner; };
	grid.special = [](void*) -> uint8_t { return tab; };
	grid.withdraw = Withdraw;
	grid.fits = [](uint8_t page, void* unit, uint64_t* local) -> uint8_t {
		return room && page == 3 && unit == &item && !*local;
	};
	auto start = [&] { return StartWithdrawal(&table, Cell, &item, Container::PersonalStash); };
	moves = 0;
	take = true;
	tab = false;
	if (start()) return false;  // full Cube
	room = true;
	take = false;
	if (start()) return false;  // full backpack or native refusal
	take = true;
	held = true;
	if (start()) return false;
	held = false;
	owner = &shared;
	if (start() || StartWithdrawal(&table, Cell, &item, Container::SharedStash)) return false;
	owner = &player;
	tab = true;
	if (start()) return false;  // a stack-tab class item only with tabItems
	if (!StartWithdrawal(&table, Cell, &item, Container::PersonalStash, true) || moves != 1 || destination != 0) return false;
	tab = false;
	return start() && moves == 2 && destination == 0;
}
}  // namespace guest_stash

int main() {
	return Check(Container::Inventory, false, false, true, 3, 4) &&
	       Check(Container::Inventory, false, false, false, 3, -1) &&
	       Check(Container::Inventory, false, true, true, 2, -1) &&
	       Check(Container::Inventory, true, false, true, 1, -1) &&
	       Check(Container::PersonalStash, true, true, true, 1, 0) &&
	       Check(Container::SharedStash, true, false, false, 1, 0) &&
	       Check(Container::SharedStash, false, false, true, 1, -1) &&
	       Check(Container::Cube, true, false, true, 1, -1) && guest_stash::Preflight() ? 0 : 1;
}
