#include "binds/guest_identify.h"
#include <cstdio>

using namespace hotkeys::guest_identify;
struct Fake {
	int unit {}, other {};
	bool available = true, mismatch = false, armed = false;
	int before {}, after = 5;
	uint32_t mask {};
	int mode() const { return mask ? after : before; }
	int* active() { return mask ? (mismatch ? &other : &unit) : (armed ? &other : nullptr); }
	int* resolve(const Source& source) { return source.code && available ? &unit : nullptr; }
	void use(int* value, uint32_t bits) { if (value == &unit) mask = bits; }
};

int main() {
	using items::ItemContainer;
	int failures = 0;
	auto check = [&](bool ok) { if (!ok) ++failures; };
	using D2RL::Inventory::Result;
	check(!CursorDecision(Result::NotFound, D2RL::InvalidItemHandle));
	check(CursorDecision(Result::Success, 1) == Decision::Continue);
	check(CursorDecision(Result::Success, D2RL::InvalidItemHandle) == Decision::Consume);
	check(CursorDecision(Result::NotFound, 1) == Decision::Consume);
	check(CursorDecision(Result::Unavailable, D2RL::InvalidItemHandle) == Decision::Consume);
	check(CursorDecision(Result::StaleHandle, 1) == Decision::Consume);
	ItemInteractionEvent event {};
	items::ItemInfo item {};
	event.container = item.container = ItemContainer::Inventory;
	check(Eligible(event, item));
	item.container = ItemContainer::Cube;
	check(!Eligible(event, item));
	event.container = item.container;
	check(Eligible(event, item));
	item.stateFlags = items::ItemStateIdentified;
	check(!Eligible(event, item));
	item.stateFlags = 0;
	Source source {};
	for (auto page : {ItemContainer::PersonalStash, ItemContainer::SharedStash, ItemContainer::CustomPage, ItemContainer::Equipment}) {
		event.container = item.container = page;
		check(Eligible(event, item) == (page == ItemContainer::PersonalStash || page == ItemContainer::SharedStash));
		item.code = Almanac;
		item.quantity = 1;
		source.Consider(item);
	}
	auto add = [&](uint32_t code, uint32_t id, int count) {
		item.container = ItemContainer::Inventory;
		item.runtimeId = id;
		item.code = code;
		item.quantity = count;
		source.Consider(item);
	};
	// A stash target needs a targeted source: the Almanac sweep covers only the backpack and Cube.
	Source stash {};
	stash.targeted = true;
	item = {.code = Almanac, .runtimeId = 20, .container = ItemContainer::Inventory, .quantity = 1};
	stash.Consider(item);
	check(!stash.code);
	item = {.code = Scroll, .runtimeId = 21, .container = ItemContainer::Inventory, .quantity = 1};
	stash.Consider(item);
	item.code = Almanac;
	stash.Consider(item);
	check(stash.code == Scroll && stash.id == 21);
	item = {};
	add(Tome, 1, 1);
	add(Scroll, 2, 0);
	Fake fake {};
	check(!source.code && Use(source, fake) == Decision::Consume && !fake.mask);
	add(Scroll, 3, 1);
	add(Scroll, 4, 1);
	check(source.id == 3 && Use(source, fake) == Decision::Continue && fake.mask == 1);
	add(Tome, 5, 2);
	add(Tome, 6, 3);
	add(Scroll, 7, 1);
	fake = {};
	check(source.id == 5 && source.quantity == 2 && Use(source, fake) == Decision::Continue && fake.mask == 1);
	fake = {};
	fake.mismatch = true;
	check(Use(source, fake) == Decision::Consume);
	fake = {};
	fake.after = 0;
	check(Use(source, fake) == Decision::Consume);
	for (int mode : {-1, 3, 4, 5, 6, 7, 8, 9, 10}) {
		fake = {};
		fake.before = mode;
		check(Use(source, fake) == Decision::Continue && !fake.mask);
	}
	for (int mode : {0, 1, 2, 5}) {
		fake = {};
		fake.before = mode;
		fake.armed = true;
		check(Use(source, fake) == Decision::Continue && !fake.mask);
	}
	fake = {};
	fake.available = false;
	check(Use(source, fake) == Decision::Consume && !fake.mask);
	add(Almanac, 8, 1);
	add(Tome, 9, 5);
	fake = {};
	check(source.id == 8 && Use(source, fake) == Decision::Consume && fake.mask == 2);

	// #2130: consecutive clicks without reopening inventory. The host updates
	// the backpack between clicks and mouse movement reverses the hand animation.
	source = {};
	add(Tome, 5, 2);
	add(Scroll, 7, 1);
	fake = {};
	check(source.code == Tome && Use(source, fake) == Decision::Continue && fake.mask == 1);
	source = {};
	add(Tome, 5, 1);
	add(Scroll, 7, 1);
	fake.mask = 0;
	fake.before = 2;
	check(source.code == Scroll && Use(source, fake) == Decision::Continue && fake.mask == 1);
	source = {};
	add(Tome, 5, 1);
	fake.mask = 0;
	check(Use(source, fake) == Decision::Consume && !fake.mask);
	add(Almanac, 8, 1);  // retrieved from stash with the panels still open
	check(Use(source, fake) == Decision::Consume && fake.mask == 2);
	fake = {};
	fake.before = 1;
	check(Use(source, fake) == Decision::Consume && fake.mask == 2);
	std::printf("Guest identify: %d failures\n", failures);
	return failures != 0;
}
