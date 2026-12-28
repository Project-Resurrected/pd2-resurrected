// A TCP/IP guest's chat replies travel as a fixed number, and the host accepts nothing else (#3433).
#include "guest_chat_reply.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace pd2::guestchat;

int failures = 0;
void check(const char* label, bool ok) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", label);
	failures += ok ? 0 : 1;
}

auto Lines(const Message& message) -> std::vector<std::string> {
	std::vector<std::string> lines;
	Render(message, [&](const char* line) { lines.emplace_back(line); });
	return lines;
}

auto Text(const Message& message) -> std::string {
	char text[MaxText];
	const uint32_t size = Format(message, text);
	return size == std::strlen(text) + 1 && size <= sizeof(text) ? text : "bad size";
}

}  // namespace

int main() {
	bool round = true, single = true;
	for (const auto reply : {Reply::Waiting, Reply::NoExpUsage, Reply::AuraUnavailable, Reply::PortalUnavailable, Reply::Portal}) {
		const auto parsed = Parse(Text({reply}));
		round = round && parsed && parsed->reply == reply;
		single = single && Lines({reply}).size() == 1 && !Lines({reply})[0].empty();
	}
	check("each fixed reply survives the trip", round);
	check("each fixed reply is one line", single);

	bool lights = true;
	for (int code = 0; code < 27; ++code) {
		const Message sent {Reply::Aura, {static_cast<Backlight>(code / 9), static_cast<Backlight>(code / 3 % 3), static_cast<Backlight>(code % 3)}};
		int equipped = 0;
		for (const auto light : sent.backlights) equipped += light == Backlight::Equipped;
		const auto parsed = Parse(Text(sent));
		lights = lights && (equipped <= 1 ? parsed && parsed->reply == Reply::Aura && parsed->backlights == sent.backlights : !parsed);
	}
	check("every backlight list survives the trip, and two equipped at once are refused", lights);

	check("the wire text is stable", Text({Reply::Waiting}) == "chat-display 0" &&
	      Text({Reply::Aura, {Backlight::Locked, Backlight::Equipped, Backlight::Unlocked}}) == "chat-display 5 021");
	check("/aura lists the three bosses, then where to equip",
	      Lines({Reply::Aura, {Backlight::Locked, Backlight::Equipped, Backlight::Unlocked}}) == std::vector<std::string> {
	          "Diablo Clone aura: locked (solo Tier 2 kill)", "Rathma aura: equipped", "Lucion aura: unlocked",
	          "Equip backlights in Inventory > Cosmetics."});

	bool refused = true;
	for (const char* text : {"", "chat-display", "chat-display ", "chat-display 6", "chat-display -1", "chat-display 0 ", "chat-display 0 hello",
	                         "chat-display 00", "chat-display 5", "chat-display 5 ", "chat-display 5 02", "chat-display 5 0211",
	                         "chat-display 5 031", "chat-display 5021", "chat-display 5 02x", " chat-display 0", "Chat-display 0",
	                         "time-display 0 30", "aura-display 0", "noexp"}) {
		if (Parse(text)) {
			std::printf("      accepted: \"%s\"\n", text);
			refused = false;
		}
	}
	check("free text, unknown numbers and other commands are refused", refused);
	return failures != 0;
}
