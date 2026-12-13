#pragma once

#include "stash_home.h"
#include <D2RLPlugin/item.h>
#include <cstdint>

namespace guest_stash {

using Container = D2RL::Items::ItemContainer;
using Check = uint8_t (*)(void*);
using Move = void (*)(void*, uint64_t*, uint8_t);

constexpr bool Ordinary(Container source, uint32_t code, uint32_t reservedPage) noexcept {
	return !reservedPage && code &&
	       (source == Container::Inventory || source == Container::PersonalStash || source == Container::SharedStash) &&
	       pd2::affinity::HomeOf(code).category == pd2::affinity::Category::None;
}

// D2R tries withdrawal first. A failed withdrawal must never turn into a deposit.
inline void Dispatch(Container source, void* widget, uint64_t cell, void* item, Check withdraw, Check special,
                     Check deposit, Move move) noexcept {
	if (withdraw(item)) {
		if (source == Container::PersonalStash || source == Container::SharedStash) move(widget, &cell, 0);
	} else if (source == Container::Inventory && !special(item) && deposit(item)) {
		move(widget, &cell, 4);
	}
}

bool Resolve(uint64_t base) noexcept;
void TryMove(void* widget, uint64_t cell, void* item, Container source) noexcept;
// Only an attempted withdrawal. The UI must observe replication before proceeding.
// tabItems also takes a Gems, Materials or Runes class item (D2R's own withdrawal ignores that check).
bool StartWithdrawal(void* widget, uint64_t cell, void* item, Container source, bool tabItems = false) noexcept;
bool Selected(Container source, uint32_t& ownerId) noexcept;

}  // namespace guest_stash
