// HUD chat (#3542). The command, push and entry constructor run synchronously. The HUD may read the
// entry later, on a different thread, after a player has left or their unit id has been reused.
#pragma once

#include "presentation_link.h"

#include <atomic>
#include <span>
#include <utility>

namespace pd2::chat {

using presentation::ChatPrefix;
void Reset(uint32_t local) noexcept;
void Badged(const char* badge, void (*show)(void*) noexcept, void* arg) noexcept;  // chat_line.h

// The host packs two terminated strings after the ten-byte header. +0x47 is the offset of the text
// in the expanded structure, not in the command. Neither string names the unit; the sender's name (shown) only has to
// match the one its record is signed for.
inline auto Sender(std::span<const uint8_t> packet, std::string_view* shown = nullptr) noexcept -> uint32_t {
	if (packet.size() < 14 || packet.size() > 327 || packet[0] != 0x26 || packet[1] != 1 || packet[3] != 0) return 0;
	const auto strings = std::string_view(reinterpret_cast<const char*>(packet.data() + 10), packet.size() - 10);
	const auto name = strings.find('\0');
	if (!name || name > presentation::MaxName) return 0;
	const auto body = strings.substr(name + 1);
	if (body.size() < 2 || body.size() > 256 || body.find('\0') != body.size() - 1) return 0;
	uint32_t id;
	std::memcpy(&id, packet.data() + 4, sizeof(id));
	if (shown) *shown = strings.substr(0, name);
	return id == UINT32_MAX ? 0 : id;
}

struct Line {
	uint64_t session {};
	ChatPrefix prefix {};
};

// One per thread. A nested command masks both the outer candidate and any push in progress.
// Only a direct player push may consume a command. Each copy must have the same native source string.
struct Scope {
	Line command {}, active {};
	const void* source {};

	template <class Next> void Dispatch(Line line, Next next) noexcept {
		const Scope previous = *this;
		*this = {line};
		next();
		*this = previous;
	}
	template <class Next> auto Push(bool direct, const void* text, Next next) noexcept -> uint64_t {
		const Line previous = active;
		const void* saved = source;
		const Line candidate = std::exchange(command, Line {});
		active = direct ? candidate : Line {};
		source = text;
		const uint64_t result = next();
		source = saved;
		active = previous;
		return result;
	}
	auto Copy(const void* text) const noexcept -> Line { return text && text == source ? active : Line {}; }
};

class Rows {
public:
	// The low word is the local player. Every transition invalidates earlier commands and rows, even
	// when the next game gives the local player the same id.
	void Reset(uint32_t local) noexcept {
		uint64_t old = Session();
		while (!session_.compare_exchange_weak(old, ((old + NextGame) & ~(NextGame - 1)) | local)) {}
	}
	auto Session() const noexcept -> uint64_t { return session_.load(); }
	auto Revision() const noexcept -> uint64_t { return revision_.load(); }

	// No waiting inside a server command. On contention invalidate every binding so even a missed
	// overwrite cannot leave the previous occupant's badge on a recycled entry.
	void Assign(const void* entry, Line line) noexcept {
		std::unique_lock lock(lock_, std::try_to_lock);
		++revision_;
		if (!lock) {
			session_.fetch_add(NextGame);
			return;
		}
		for (auto& b : slots_)
			if (b.entry == entry) b = {};
		if (entry && line.session == Session() && (!line.prefix.title.empty() || !line.prefix.badgeSprite.empty()))
			slots_[cursor_++ % slots_.size()] = {entry, line};
	}
	auto Lookup(const void* entry) noexcept -> Line {
		std::unique_lock lock(lock_, std::try_to_lock);
		if (lock && entry)
			for (const auto& b : slots_)
				if (b.entry == entry && b.line.session == Session()) return b.line;
		return {};
	}

private:
	static constexpr uint64_t NextGame = uint64_t{1} << 32;
	struct Binding {
		const void* entry;
		Line line;
	};
	std::atomic<uint64_t> session_ {};
	std::atomic<uint64_t> revision_ {};
	std::mutex lock_;
	std::array<Binding, 64> slots_ {};  // 19 HUD entries, up to three copies per push
	size_t cursor_ {};
};

constexpr int Width = 1100, Height = 50, MaxLineHeight = 80, BadgeSize = 40, BadgeSpace = 46, TitleSpace = 328;
struct Prefix {
	int badge;
	bool title;
	constexpr auto Inset() const noexcept -> int { return (badge ? BadgeSpace : 0) + (title ? TitleSpace : 0); }
	constexpr auto Fits(int pixels, float scale, int height) const noexcept -> bool {
		return Inset() && height >= Height && height <= MaxLineHeight &&
		       pixels > 0 && pixels <= (Width - Inset()) * scale;
	}
};
constexpr auto Select(ChatPrefix p) noexcept -> Prefix {
	return {p.badgeSprite == "PANEL\\pd2r\\member_1" ? 1 : p.badgeSprite == "PANEL\\pd2r\\member_2" ? 2 :
	        p.badgeSprite == "PANEL\\pd2r\\member_3" ? 3 : 0, p.title == "[Genesis Founder] "};
}

}  // namespace pd2::chat
