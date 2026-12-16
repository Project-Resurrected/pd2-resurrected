#pragma once

// Alpha League session hint for the launcher (#3472, protocol in docs/alpha-session-hint.md). Pure helpers only.

#include <cstdint>
#include <cstdio>

namespace pd2::alpha {

constexpr size_t RunLength = 32;
constexpr char HintFile[] = "pd2r-session.json";

// PD2R_ALPHA_RUN: exactly 32 lowercase hex digits.
inline auto ValidRun(const char* run) noexcept -> bool {
	if (run == nullptr) return false;
	size_t n = 0;
	for (; run[n] != '\0'; ++n) {
		const char c = run[n];
		if (n == RunLength || !((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
	}
	return n == RunLength;
}

// modinfo.json savepath (set_home.h SavePath form, '/' already '\\') of the launcher's Alpha profile: PD2RLeague.
inline auto Profile(const char* savepath) noexcept -> bool {
	constexpr char Name[] = "PD2RLeague";
	if (savepath == nullptr) return false;
	size_t i = 0;
	for (; Name[i] != '\0'; ++i) {
		const char c = savepath[i] >= 'A' && savepath[i] <= 'Z' ? savepath[i] - 'A' + 'a' : savepath[i];
		const char want = Name[i] >= 'A' && Name[i] <= 'Z' ? Name[i] - 'A' + 'a' : Name[i];
		if (c != want) return false;
	}
	return savepath[i] == '\0' || (savepath[i] == '\\' && savepath[i + 1] == '\0');
}

// The JSON document; returns its length, or 0 when it does not fit.
inline auto Format(char* out, size_t size, const char* run, uint32_t pid, uint64_t generation, bool inGame) noexcept
    -> size_t {
	const int n = std::snprintf(out, size, "{\"version\":1,\"run\":\"%s\",\"pid\":%lu,\"generation\":%llu,\"state\":\"%s\"}\n",
	                            run, static_cast<unsigned long>(pid), static_cast<unsigned long long>(generation),
	                            inGame ? "in-game" : "left");
	return n > 0 && static_cast<size_t>(n) < size ? static_cast<size_t>(n) : 0;
}

// Latest state only (caller holds the lock). A rejoin before the writer runs replaces the unpublished "left":
// readers see the newest generation, and published generations only grow.
struct Hint {
	uint64_t generation = 0;
	bool inGame = false;
	bool pending = false;
	void Queue(bool state) noexcept {
		++generation;
		inGame = state;
		pending = true;
	}
	auto Take(uint64_t* outGeneration, bool* outInGame) noexcept -> bool {
		if (!pending) return false;
		pending = false;
		*outGeneration = generation;
		*outInGame = inGame;
		return true;
	}
};

}  // namespace pd2::alpha
