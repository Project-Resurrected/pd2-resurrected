#include "binds/guest_stash.h"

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

int main() {
	return Check(Container::Inventory, false, false, true, 3, 4) &&
	       Check(Container::Inventory, false, false, false, 3, -1) &&
	       Check(Container::Inventory, false, true, true, 2, -1) &&
	       Check(Container::Inventory, true, false, true, 1, -1) &&
	       Check(Container::PersonalStash, true, true, true, 1, 0) &&
	       Check(Container::SharedStash, true, false, false, 1, 0) &&
	       Check(Container::SharedStash, false, false, true, 1, -1) &&
	       Check(Container::Cube, true, false, true, 1, -1) ? 0 : 1;
}
