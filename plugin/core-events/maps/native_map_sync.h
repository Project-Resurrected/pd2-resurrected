#pragma once

#include "native_area.h"
#include "native_map.h"
#include "native_map_panel.h"

#include <array>
#include <cstring>

namespace native_map_panel::sync {

struct Properties {
	std::array<Stat, MaxStats> stats {};
	uint32_t count {};
	uint32_t identified {};
};

struct Map {
	d2r::Game* game {};
	Properties properties {};
	std::array<bool, native_map::LastLevel - native_map::FirstLevel + 1> levels {};

	void Add(int32_t entry) noexcept {
		if (!native_map::IsNativeMapLevel(entry)) return;
		levels[entry - native_map::FirstLevel] = true;
		if (const auto* floors = native_area::OtherLevels(entry)) {
			for (size_t i = 0; i < 3 && native_map::IsNativeMapLevel(floors[i]); ++i)
				levels[floors[i] - native_map::FirstLevel] = true;
		}
	}

	bool Contains(int32_t level) const noexcept {
		return native_map::IsNativeMapLevel(level) && levels[level - native_map::FirstLevel];
	}
};

// Only the displayable rolls go over the wire. Keep original ids for guest localization.
inline bool Visible(const Stat& stat, bool identified) noexcept {
	if (stat.id < 0 || stat.id > ItemQuantity) return false;
	const auto out = DisplayRoute(stat);
	if (out.route == native_stats::Route::Area) {
		if (out.stat == native_area::AreaLevel) return false;
		if (out.stat == native_area::Density || out.stat == native_area::Rarity) return true;
	}
	return ShowsRoll(out, identified);
}

struct Request {
	uint32_t serial;
	int32_t level;
};
struct Reply {
	Request request;
	Properties properties;
};
static_assert(sizeof(Request) == 8 && sizeof(Reply) == 16 + 12 * MaxStats);

inline Reply Snapshot(const Map& map, Request request) noexcept {
	Reply reply {request, {}};
	if (!map.Contains(request.level)) return reply;
	auto& out = reply.properties;
	out.identified = map.properties.identified;
	for (size_t i = 0; i < map.properties.count; ++i) {
		const Stat stat = map.properties.stats[i];
		if (Visible(stat, out.identified != 0)) out.stats[out.count++] = stat;
	}
	return reply;
}

struct Guest {
	uint32_t serial {};
	Request pending {};
	uint64_t deadline {}, expires {};
	Properties properties {};

	void Clear() noexcept {
		pending = {};
		expires = 0;
		properties = {};
	}

	bool Expire(uint64_t now) noexcept {
		if (!expires || now < expires) return false;
		// A newer request can still be in flight.
		expires = 0;
		properties = {};
		return true;
	}

	Request Issue(int32_t level, uint64_t now) noexcept {
		if (++serial == 0) ++serial;
		deadline = now + 2000;
		return pending = {serial, level};
	}

	bool Accept(const Reply& reply, uint64_t now) noexcept {
		const auto& in = reply.properties;
		if (!pending.serial || reply.request.serial != pending.serial || reply.request.level != pending.level ||
		    now >= deadline || in.count > MaxStats || in.identified > 1) return false;
		for (size_t i = 0; i < in.count; ++i) {
			const auto stat = in.stats[i];
			// Format combines up to MaxStats values in one signed integer.
			if (!Visible(stat, in.identified != 0) || stat.value > INT32_MAX / int32_t(MaxStats) ||
			    stat.value < INT32_MIN / int32_t(MaxStats)) return false;
		}
		pending = {};
		expires = now + 6000;
		properties = in;
		return true;
	}
};

void Install(const D2RL::PluginContext* context) noexcept;
void Travel(bool newGame) noexcept;
bool Read(int32_t level, uint64_t& revision, Properties& properties) noexcept;

}  // namespace native_map_panel::sync
