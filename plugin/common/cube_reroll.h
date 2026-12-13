// core-rules: bind a Demonic Cube press to its two inputs (#2134).
#pragma once

#include <cstdint>

namespace pd2::reroll {

// Runtime ids are unique among live items in a game. A peer naming the presser
// is only a candidate until its SDK cube proves ownership of both inputs.
struct Input {
	uint32_t id {};
	int32_t quantity {};
	bool operator==(const Input&) const = default;
};

struct Inputs {
	Input target, material;
	int count = 0;

	void Add(bool cube, uint32_t id, int32_t quantity) noexcept {
		(cube ? material : target) = {id, quantity};
		++count;
	}

	auto Valid() const noexcept -> bool {
		return count == 2 && target.quantity > 0 && material.quantity > 0 && target.id != material.id;
	}

	auto Matches(const Inputs& other) const noexcept -> bool {
		return Valid() && other.count == count && other.target == target && other.material == material;
	}
};

}  // namespace pd2::reroll
