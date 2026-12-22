// core-ui: D2R's own local chat push (#3567). No SDK service shows a line outside a chat callback, so this calls the
// game's function: no packet, no host. Found by signature; notes in d2r-tools docs/reverse-engineering/local-chat.md.
#pragma once

#include "sig.h"

#include <cstdint>
#include <cstring>
#include <iterator>
#include <string_view>

namespace pd2::whisper {

// Starts past the first 14 bytes: core-rules (chatrows) hooks the entry.
inline sigscan::Entry PushSite {"ChatPushBody", "whisper", sigscan::Kind::Code, -14, 0,
    "57 41 55 41 57 49 8d ab 08 fd ff ff 48 81 ec c8 03 00 00"};
// The store getter's own code matches 40 functions. This call site is unique, and the instruction after the call sets the
// store's "show every channel" flag, so it gives that offset too.
inline constexpr char StoreCall[] = "48 8b cb e8 ?? ?? ?? ?? e8 ?? ?? ?? ?? c6 80 ?? ?? ?? ?? 01 eb ?? 48 8d 4d ?? 48 c7 45";
inline sigscan::Entry StoreSite {"ChatStore", "whisper", sigscan::Kind::Rip, 9, 13, StoreCall};
inline sigscan::Entry FlagSite {"ChatStoreFlag", "whisper", sigscan::Kind::Code, 15, 0, StoreCall};

class Chat {
public:
	// The name of the missing signature, or null when the chat can be used.
	auto Find(uint64_t exeBase) noexcept -> const char* {
		sigscan::Entry* const sites[] = {&PushSite, &StoreSite, &FlagSite};
		push_ = nullptr;
		sigscan::Resolve(sites, std::size(sites), exeBase, nullptr, 0);
		for (const auto* site : sites)
			if (site->state != sigscan::State::Ok) return site->name;
		std::memcpy(&flag_, reinterpret_cast<const void*>(FlagSite.address), sizeof(flag_));
		if (flag_ >= 0x1000000) return FlagSite.name;
		store_ = reinterpret_cast<Store>(StoreSite.address);
		push_ = reinterpret_cast<Push>(PushSite.address);
		return nullptr;
	}
	auto Ready() const noexcept -> bool { return push_ != nullptr; }

	// UI thread, in a game. The game copies the text.
	void Show(std::string_view text, uint32_t colour) const noexcept {
		auto* store = push_ ? static_cast<uint8_t*>(store_()) : nullptr;
		if (!store || text.empty()) return;
		const Str line {text.data(), text.size(), Borrowed | text.size(), {}};
		Channel channel {4, {channel.name.inlined, 0, Borrowed | 15, {}}};  // the local channel, as D2RLoader's own lines
		alignas(16) uint8_t none[4][16] {};                                  // account, character, epoch, report: absent
		store[flag_] = 1;                                                    // D2RLoader does the same: else a filtered chat hides it
		push_(store, &line, colour, 0, &channel, none[0], none[1], none[2], none[3], 0);
	}

private:
	static constexpr uint64_t Borrowed = 0x8000000000000000;  // the game does not free it
	struct Str {
		const char* data;
		uint64_t size, capacity;
		char inlined[16];
	};
	struct Channel {
		uint64_t kind;
		Str name;
	};
	using Store = void* (*)() noexcept;
	using Push = uint64_t (*)(void*, const void*, uint32_t, uint8_t, void*, void*, void*, void*, void*, uint8_t) noexcept;
	Store store_ {};
	Push push_ {};
	uint32_t flag_ {};
};

}  // namespace pd2::whisper
