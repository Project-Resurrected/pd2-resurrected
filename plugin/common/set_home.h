// /set-home (#1144): PD2's `.set-home 0-5` (ProjectDiablo.dll 0x10363e90), with no engine types so it builds on the host.
// core-rules/set_home.cpp runs it on the authoritative game; plugin/tests/set_home_check.cpp checks it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace pd2::sethome {

inline constexpr int Invalid = -1;

// The argument as PD2 takes it: one number 0-5 (0 clears), spaces round it allowed; anything else is Invalid.
inline auto ParseAct(const char* args) noexcept -> int {
	if (args == nullptr) {
		return Invalid;
	}
	while (*args == ' ' || *args == '\t') {
		++args;
	}
	if (*args < '0' || *args > '5') {
		return Invalid;
	}
	const int act = *args++ - '0';
	while (*args == ' ' || *args == '\t') {
		++args;
	}
	return *args == '\0' ? act : Invalid;
}

// The quest whose bit 0 says the player reached the act in that difficulty, by zero-based act: PD2's 0x1037f110
// (act I always; II-V: the "traveled to" flags 7, 15, 23 and 28).
inline auto ReachedQuest(int act0) noexcept -> int {
	constexpr int Quests[] = {-1, 7, 15, 23, 28};
	return act0 >= 0 && act0 < 5 ? Quests[act0] : -2;
}

// A character name and its terminator: UTF-8 of at most 60 bytes (D2R's own check, 0x5ff7a0; its copies take 0x3d).
inline constexpr size_t NameBytes = 61;

// The bytes of the name character at `s`, or 0 when no name holds it: a letter, '-' or '_' in ASCII, and well-formed
// UTF-8 from U+00C0, where D2R's other alphabets start (0x469ed4: accents, Cyrillic, Korean, CJK, Thai, Japanese).
inline auto NameCharacter(const char* s) noexcept -> size_t {
	const auto byte = [s](size_t i) noexcept { return static_cast<unsigned char>(s[i]); };
	const auto c = byte(0);
	if (c < 0x80) {
		return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' ? 1 : 0;
	}
	const size_t n = c < 0xC3 ? 0 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : c < 0xF5 ? 4 : 0;
	for (size_t i = 1; i < n; ++i) {
		if ((byte(i) & 0xC0) != 0x80) {
			return 0;  // the end of the text too
		}
	}
	const bool overlong = (c == 0xE0 && byte(1) < 0xA0) || (c == 0xF0 && byte(1) < 0x90);
	const bool outside = (c == 0xED && byte(1) >= 0xA0) || (c == 0xF4 && byte(1) >= 0x90);  // a surrogate, past U+10FFFF
	return overlong || outside ? 0 : n;
}

// The bytes of a character name, 2-15 of those characters; 0 for any other text.
inline auto NameSize(const char* name) noexcept -> size_t {
	size_t n = 0;
	size_t characters = 0;
	for (; name != nullptr && name[n] != '\0'; ++characters) {
		const size_t bytes = NameCharacter(name + n);
		if (bytes == 0 || characters >= 15) {
			return 0;
		}
		n += bytes;
	}
	return characters >= 2 ? n : 0;
}

// A character name that is safe as a file name. It comes from a guest's save on a host, so it is checked before it
// names a file.
inline auto SafeName(const char* name) noexcept -> bool {
	const size_t n = NameSize(name);
	if (n == 3) {  // Windows device names: "Con.home" opens the console, not a file
		const auto is = [&](const char* d) {
			for (int i = 0; i < 3; ++i) {
				if ((name[i] | 0x20) != d[i]) {
					return false;
				}
			}
			return true;
		};
		return !is("con") && !is("prn") && !is("aux") && !is("nul");
	}
	return n != 0;
}

// The path of a text that holds a character name. D2R reads it as UTF-8 for its files (0x122cff0); a std::string would go
// through the Windows code page.
inline auto NamePath(std::string_view text) -> std::filesystem::path {
	return std::u8string(text.begin(), text.end());
}

// modinfo.json's "savepath" value (d2r-tools multispec's ModinfoSavePath): "" when the key is missing, false when the
// value does not fit or is not a string.
inline auto SavePath(const char* json, char* out, size_t size) noexcept -> bool {
	out[0] = '\0';
	const char* c = json;
	for (; c != nullptr && *c != '\0'; ++c) {
		if (c[0] == '"' && c[1] == 's' && c[2] == 'a' && c[3] == 'v' && c[4] == 'e' && c[5] == 'p' && c[6] == 'a' &&
		    c[7] == 't' && c[8] == 'h' && c[9] == '"') {
			break;
		}
	}
	if (c == nullptr || *c == '\0') {
		return true;
	}
	for (c += 10; *c == ' ' || *c == '\t' || *c == '\r' || *c == '\n' || *c == ':'; ++c) {
	}
	if (*c++ != '"') {
		return false;
	}
	size_t n = 0;
	for (; *c != '\0' && *c != '"'; ++c) {
		if (*c == '\\' && c[1] != '\0') {
			++c;
		}
		if (n + 1 >= size) {
			out[0] = '\0';
			return false;
		}
		out[n++] = *c == '/' ? '\\' : *c;
	}
	while (n > 0 && out[n - 1] == '\\') {
		--n;
	}
	out[n] = '\0';
	return *c == '"';
}

// PD2's replies (0x10363e90), with the slash D2R's chat uses.
inline constexpr const char* Cleared = "Cleared home town.";
inline constexpr const char* NoAccess = "You don't have access to this act yet.";
inline constexpr const char* BadArgument =
    "Invalid act number selected. Please select from 0 to 5, like '/set-home 2' for Act 2.";

}  // namespace pd2::sethome
