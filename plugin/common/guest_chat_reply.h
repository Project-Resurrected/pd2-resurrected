// core-rules: chat replies a TCP/IP guest cannot show itself, as the loader's local reply never appears there (#3433).
// The guest sends its host the reply's number, never its text, and the host writes the lines to that guest alone, as
// /played does (character_time_reply.h). Single-player and the host render the same lines locally.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string_view>

namespace pd2::guestchat {

inline constexpr char Prefix[] = "chat-display ";
inline constexpr size_t MaxText = 24;

// Sent between a guest and its host: add at the end only.
enum class Reply : uint8_t { Waiting, NoExpUsage, AuraUnavailable, PortalUnavailable, Portal, Aura };
enum class Backlight : uint8_t { Locked, Unlocked, Equipped };

struct Message {
	Reply reply;
	std::array<Backlight, 3> backlights {};  // Aura only: in the order of cosmetic_aura.h's Bosses
};

// The command text with its terminator; returns the size to send
inline auto Format(const Message& message, char (&out)[MaxText]) noexcept -> uint32_t {
	char lights[2 + std::tuple_size_v<decltype(Message::backlights)>] {};
	if (message.reply == Reply::Aura) {
		lights[0] = ' ';
		for (size_t i = 0; i < message.backlights.size(); ++i) {
			lights[i + 1] = static_cast<char>('0' + static_cast<int>(message.backlights[i]));
		}
	}
	return static_cast<uint32_t>(std::snprintf(out, sizeof(out), "%s%d%s", Prefix, static_cast<int>(message.reply), lights)) + 1;
}

inline auto Parse(std::string_view text) noexcept -> std::optional<Message> {
	if (!text.starts_with(Prefix)) return std::nullopt;
	text.remove_prefix(sizeof(Prefix) - 1);
	if (text.empty() || text[0] < '0' || text[0] > '0' + static_cast<int>(Reply::Aura)) return std::nullopt;
	Message message {static_cast<Reply>(text[0] - '0')};
	text.remove_prefix(1);
	if (message.reply != Reply::Aura) return text.empty() ? std::optional(message) : std::nullopt;
	if (text.size() != 1 + message.backlights.size() || text[0] != ' ') return std::nullopt;
	int equipped = 0;
	for (size_t i = 0; i < message.backlights.size(); ++i) {
		const char status = text[i + 1];
		if (status < '0' || status > '2') return std::nullopt;
		message.backlights[i] = static_cast<Backlight>(status - '0');
		equipped += message.backlights[i] == Backlight::Equipped;
	}
	return equipped <= 1 ? std::optional(message) : std::nullopt;
}

template<class Say>
void Render(const Message& message, Say say) noexcept {
	switch (message.reply) {
	case Reply::Waiting: say("Request sent. Move within eight seconds and retry if the host does not reply."); return;
	case Reply::NoExpUsage: say("Use /noexp without arguments."); return;
	case Reply::AuraUnavailable: say("Cosmetic auras are unavailable."); return;
	case Reply::PortalUnavailable: say("Town portals are unavailable."); return;
	case Reply::Portal: say("Equip town portals in Inventory > Cosmetics."); return;
	case Reply::Aura: break;
	}
	constexpr const char* Titles[] = {"Diablo Clone", "Rathma", "Lucion"};
	constexpr const char* Statuses[] = {"locked (solo Tier 2 kill)", "unlocked", "equipped"};
	for (size_t i = 0; i < message.backlights.size(); ++i) {
		char line[80];
		std::snprintf(line, sizeof(line), "%s aura: %s", Titles[i], Statuses[static_cast<size_t>(message.backlights[i])]);
		say(line);
	}
	say("Equip backlights in Inventory > Cosmetics.");
}

}  // namespace pd2::guestchat
