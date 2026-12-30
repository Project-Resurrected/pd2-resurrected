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

// D2R's rule for a character name, read from its own check (0x4686b0 tries one pattern per alphabet, built at 0x46ae70 from
// the lists at 0x469ed4; the same lists in 95032): 2-15 characters, every letter from one alphabet, and at most one '-'
// or '_', between two letters. D2R neither makes nor lists a character with another name.
enum Alphabet : uint32_t { Latin = 1, Cyrillic = 2, Korean = 4, Chinese = 8, Thai = 16, Japanese = 32 };
struct Letters {
	uint32_t first, last;
	Alphabet alphabet;
};
inline constexpr Letters NameLetters[] = {
	{0x41, 0x5A, Latin},          {0x61, 0x7A, Latin},          {0xC0, 0xD6, Latin},       {0xD8, 0xF6, Latin},
	{0xF8, 0x17E, Latin},         {0x180, 0x188, Latin},        {0x190, 0x198, Latin},     {0x1C0, 0x217, Latin},
	{0x400, 0x4FF, Cyrillic},     {0x500, 0x52F, Cyrillic},     {0xAC00, 0xD7AF, Korean},  {0x3400, 0x4DBF, Chinese},
	{0x4E00, 0x9FFF, Chinese},    {0xF900, 0xFAFF, Chinese},    {0xE00, 0xE7F, Thai},      {0x3041, 0x3096, Japanese},
	{0x30A0, 0x30FF, Japanese},   {0x3400, 0x4DB5, Japanese},   {0x4E00, 0x9FCB, Japanese}, {0xF900, 0xFA6A, Japanese},
};

// The alphabets that hold this letter, as Alphabet bits; 0 for any other character.
inline auto AlphabetsOf(uint32_t letter) noexcept -> uint32_t {
	uint32_t alphabets = 0;
	for (const Letters& range : NameLetters) {
		alphabets |= letter >= range.first && letter <= range.last ? range.alphabet : 0;
	}
	return alphabets;
}

// The character at `s` and its bytes; 0 for the end of the text and for broken UTF-8. No alphabet reaches past U+FFFF, so
// a character of 4 bytes is none here. A longer form of a shorter character gives a value below its first one: 0 too.
inline auto NextCharacter(const char* s, size_t& bytes) noexcept -> uint32_t {
	const auto byte = [s](size_t i) noexcept { return static_cast<uint32_t>(static_cast<unsigned char>(s[i])); };
	const uint32_t c = byte(0);
	bytes = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 0;
	if (bytes < 2) {
		return bytes == 1 ? c : 0;
	}
	uint32_t character = c & (bytes == 2 ? 0x1F : 0x0F);
	for (size_t i = 1; i < bytes; ++i) {
		if ((byte(i) & 0xC0) != 0x80) {
			return 0;  // the end of the text too
		}
		character = character << 6 | (byte(i) & 0x3F);
	}
	return character < (bytes == 2 ? 0x80u : 0x800u) ? 0 : character;
}

// The bytes of a character name D2R accepts; 0 for any other text.
inline auto NameSize(const char* name) noexcept -> size_t {
	size_t at = 0, characters = 0;
	uint32_t alphabets = ~0u;
	bool sign = false, letter = false;  // a '-' or '_' came; the last character was a letter
	while (name != nullptr && name[at] != '\0') {
		size_t bytes = 0;
		const uint32_t character = NextCharacter(name + at, bytes);
		if (character == 0 || ++characters > 15) {
			return 0;
		}
		if (character == '-' || character == '_') {
			if (sign || !letter) {
				return 0;
			}
			sign = true;
			letter = false;
		} else {
			alphabets &= AlphabetsOf(character);
			if (alphabets == 0) {
				return 0;
			}
			letter = true;
		}
		at += bytes;
	}
	return characters >= 2 && letter ? at : 0;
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
