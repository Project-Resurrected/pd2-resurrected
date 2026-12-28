// core-rules: which item type layers of a stat count for the wielded weapon (PD2's per-hand sum, ProjectDiablo.dll 0x10381720), with
// no engine types so tests/hand_layers_check.cpp builds it on the host. A weapon mastery puts its stats on the layer of its passiveitype:
// One Handed Weapon Mastery on 1han, Two Handed Weapon Mastery on 2han (docs/research/skills/w35-melee-splash-extras.md, Radius).
#pragma once

#include <cstdint>

namespace pd2::hand_layers {

enum class Layer : uint8_t { TwoHand, OneHand, Other };      // itemtypes 2han, 1han, any other
enum class Other : uint8_t { Empty, Same, Another };         // the other hand: nothing, the wielded weapon itself, another item

struct Hands {
	Other other = Other::Empty;
	bool twoHanded = false;   // the wielded weapon is of type 2han
	bool dualWields = false;  // the class can hold two weapons (D2Common #10747: Barbarian, Assassin)
};

// isType: the wielded weapon is of the layer's item type
constexpr auto Counts(Layer layer, bool isType, const Hands& hands) noexcept -> bool {
	switch (layer) {
	case Layer::TwoHand:
		return isType && hands.other != Other::Another;
	case Layer::OneHand:  // a two-handed sword held in one hand counts as one-handed
		return isType ? hands.other != Other::Same : hands.twoHanded && hands.dualWields && hands.other == Other::Another;
	default:
		return isType;
	}
}

}  // namespace pd2::hand_layers
