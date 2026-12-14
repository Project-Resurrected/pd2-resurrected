// core-rules: the DPS Counter companion's credit service (synpoox/d2r-tools dps-counter, src/credit_service.h), and
// PD2's open wounds and crushing blow credits to the damage meter (#3386). Pure C++ with no engine or SDK headers, so a
// host check exercises it (plugin/tests/dps_credit_check.cpp).
#pragma once

#include <cstdint>

namespace pd2r::dps {

// A copy of the companion's table: provider "dps-counter", name "dps-counter.credit.v1". New fields go at the end.
inline constexpr const char* CreditProvider = "dps-counter";
inline constexpr const char* CreditName = "dps-counter.credit.v1";
inline constexpr uint32_t CreditVersion = 1;

struct CreditServiceV1 {
	uint32_t serviceSize;
	uint32_t serviceVersion;
	// Server thread: `life` whole life points that player unit `playerId` dealt; the counter keeps only its own player's.
	void (*credit)(uint32_t playerId, int64_t life) noexcept;
};

// PD2's open wounds credit (ProjectDiablo.dll event 15, 0x10346760 to 0x10346846), in whole life, for a hit whose own
// damage is `damage` per frame (1/256 life):
// - a new list or one below 3 stacks: 5 frames of the hit, (5 x damage) >> 8;
// - a list already at 3 stacks (the hit only refreshes it): damage x (125 - frames it had left) / 125 / 100, as PD2's
//   0x1037c530 (a x ratio / 100 in doubles, truncated); the frames left are unsigned, so an ended list gives nothing.
// At most the target's life (`targetLife`, 1/256); 0 or less credits nothing.
inline auto OpenWoundsCredit(int32_t damage, bool refresh, uint32_t framesLeft, int32_t targetLife) noexcept -> int32_t {
	int32_t credit = (damage * 5) / 256;
	if (refresh) {
		const double ratio = (125.0 - static_cast<double>(framesLeft)) / 125.0;
		const double value = damage * ratio / 100.0;
		credit = value > 2147483647.0 ? INT32_MAX : value < -2147483648.0 ? INT32_MIN : static_cast<int32_t>(value);
	}
	const int32_t life = targetLife / 256;
	return credit > life ? life : credit;
}

// PD2's crushing blow credit (event 16, 0x10346d3f to 0x10346dc3): after the life is set down, when the blow (1/256
// life, after damageresist) is above 0, min(the target's life now, the blow) / 256, truncated. The life is read after
// the blow, so a blow that kills credits nothing.
inline auto CrushingBlowCredit(double blow, int32_t lifeAfter) noexcept -> int32_t {
	if (!(blow > 0.0)) {
		return 0;
	}
	const double credited = (static_cast<double>(lifeAfter) < blow ? static_cast<double>(lifeAfter) : blow) / 256.0;
	return credited > 0.0 ? static_cast<int32_t>(credited) : 0;
}

}  // namespace pd2r::dps
