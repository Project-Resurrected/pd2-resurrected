// core-ui: account whispers (#3567), global chat and notices (#3597) without the game: what the player typed, the
// launcher pipe's messages, the lines to show and the reply target. whisper.cpp runs it. Protocol and rules: docs/features/account-whispers.md.
#pragma once

#include "account_appearance.h"  // detail::Json, TitleText
#include "player_store.h"        // ProgressMode

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pd2::whisper {

using persistence::ProgressMode;

constexpr size_t MaxRequest = 4 * 1024, MaxReply = 16 * 1024;
constexpr size_t MaxChars = 500, MaxBytes = 2000;  // one whisper
constexpr size_t GlobalChars = 255, GlobalBytes = 1000;
constexpr size_t LineBytes = 280;                  // one chat line, prefix included
constexpr size_t MaxOutbox = 4;
constexpr int MaxTries = 3;
// D2R text colours. 2 is the green of the game's own FONTCOLOR_WHISPER; 8 is orange.
constexpr uint32_t WhisperColour = 2, NoteColour = 8, GlobalColour = 3, NoticeColour = 4, UrgentColour = 1;

// ---- text ----

// A PD2R username: [A-Za-z][A-Za-z0-9_-]{2,15}
constexpr auto ValidName(std::string_view s) noexcept -> bool {
	const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
	if (s.size() < 3 || s.size() > 16 || !letter(s[0])) return false;
	return std::all_of(s.begin(), s.end(), [&](char c) { return letter(c) || (c >= '0' && c <= '9') || c == '_' || c == '-'; });
}

constexpr auto Trim(std::string_view s) noexcept -> std::string_view {
	while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
	while (!s.empty() && s.back() == ' ') s.remove_suffix(1);
	return s;
}

constexpr auto Unquoted(std::string_view s) noexcept -> std::string_view {
	return s.size() > 2 && s.front() == '"' && s.back() == '"' ? s.substr(1, s.size() - 2) : s;
}

// "Name message" or "\"Name\" message". The message keeps its own quotes and spaces. False without both parts.
constexpr auto ParseWhisper(std::string_view args, std::string_view& to, std::string_view& text) noexcept -> bool {
	args = Trim(args);
	const size_t space = args.find(' ');
	if (space == std::string_view::npos) return false;
	to = Unquoted(args.substr(0, space));
	text = Trim(args.substr(space));
	return !text.empty();
}

inline auto TooLong(std::string_view text, size_t maxChars = MaxChars, size_t maxBytes = MaxBytes) noexcept -> bool {
	const auto chars = std::count_if(text.begin(), text.end(), [](char c) { return (static_cast<uint8_t>(c) & 0xc0) != 0x80; });
	return text.size() > maxBytes || static_cast<size_t>(chars) > maxChars;
}

// Player text as plain text: no control characters, and neither character that starts a D2R colour code: U+00FF, and
// U+E07E, which the game turns it into. The other private-use characters go too: the game has no glyph for them.
inline auto Plain(std::string_view text) -> std::string {
	std::string out;
	for (size_t i = 0; i < text.size(); ++i) {
		const auto c = static_cast<uint8_t>(text[i]);
		const auto next = i + 1 < text.size() ? static_cast<uint8_t>(text[i + 1]) : uint8_t {0};
		if (c < 0x20 || c == 0x7f) out += ' ';
		else if (c == 0xc3 && next == 0xbf) out += 'y', ++i;
		else if (c == 0xc2 && next >= 0x80 && next < 0xa0) out += ' ', ++i;
		else if (c == 0xee || (c == 0xef && next >= 0x80 && next < 0xa4)) i += 2;  // U+E000 to U+F8FF
		else if (c != 0xff) out += text[i];
	}
	return out;
}

// What a player wrote in public: without square brackets, no part of it looks like [System], [Global] or a title.
inline auto Unbracketed(std::string text) -> std::string {
	std::replace(text.begin(), text.end(), '[', '(');
	std::replace(text.begin(), text.end(), ']', ')');
	return text;
}

// Lines of at most LineBytes, cut between characters. Each starts with `prefix`, so no line can pose as another player's.
inline auto Split(std::string_view prefix, std::string_view text) -> std::vector<std::string> {
	std::vector<std::string> out;
	const size_t room = LineBytes - std::min(prefix.size(), LineBytes / 2);
	do {
		size_t n = std::min(room, text.size());
		if (n < text.size())
			for (size_t back = 0; back < 3 && (static_cast<uint8_t>(text[n]) & 0xc0) == 0x80; ++back) --n;
		out.push_back(std::string(prefix) + std::string(text.substr(0, n)));
		text.remove_prefix(n);
	} while (!text.empty());
	return out;
}

// ---- JSON ----

inline auto Quote(std::string_view s) -> std::string {
	std::string out = "\"";
	for (const char c : s) {
		if (static_cast<uint8_t>(c) < 0x20) {
			char hex[8];
			std::snprintf(hex, sizeof(hex), "\\u%04x", static_cast<unsigned>(static_cast<uint8_t>(c)));
			out += hex;
			continue;
		}
		if (c == '"' || c == '\\') out += '\\';
		out += c;
	}
	return out + '"';
}

// The value of a string detail::Json accepted. False for half a surrogate pair.
inline auto Unquote(std::string_view raw, std::string& out) -> bool {
	const auto hex = [&](size_t at) {
		uint32_t v = 0;
		for (size_t i = at; i < at + 4; ++i) v = v * 16 + static_cast<uint32_t>(raw[i] <= '9' ? raw[i] - '0' : (raw[i] | 0x20) - 'a' + 10);
		return v;
	};
	out.clear();
	for (size_t i = 0; i < raw.size(); ++i) {
		if (raw[i] != '\\') {
			out += raw[i];
			continue;
		}
		const char e = raw[++i];
		if (e != 'u') {
			constexpr std::string_view From = "bfnrt", To = "\b\f\n\r\t";
			const size_t n = From.find(e);
			out += n == std::string_view::npos ? e : To[n];
			continue;
		}
		uint32_t c = hex(i + 1);
		i += 4;
		if (c >= 0xd800 && c < 0xe000) {
			if (c >= 0xdc00 || raw.substr(i + 1, 2) != "\\u") return false;
			const uint32_t low = hex(i + 3);
			if (low < 0xdc00 || low >= 0xe000) return false;
			c = 0x10000 + ((c - 0xd800) << 10) + (low - 0xdc00);
			i += 6;
		}
		if (c < 0x80) out += static_cast<char>(c);
		else if (c < 0x800) out += static_cast<char>(0xc0 | c >> 6), out += static_cast<char>(0x80 | (c & 63));
		else {
			if (c < 0x10000) out += static_cast<char>(0xe0 | c >> 12);
			else out += static_cast<char>(0xf0 | c >> 18), out += static_cast<char>(0x80 | (c >> 12 & 63));
			out += static_cast<char>(0x80 | (c >> 6 & 63)), out += static_cast<char>(0x80 | (c & 63));
		}
	}
	return true;
}

struct Received {
	int64_t seq = 0;
	std::string kind, name, text;                  // name: empty on a note and a notice
	std::string mode, title, badge, priority;      // mode, title, badge: global; priority: notice
	bool banner = false;
};
struct Answer {
	bool ok = false;
	std::string error;
	std::vector<Received> lines;
};

// One of {"ok":true}, {"error":"<code>"} and {"lines":[...]}. A line's unknown members are skipped, and a line of an
// unknown kind needs only its seq, so that a newer launcher can add both.
inline auto ParseAnswer(std::string_view s, Answer& out) -> bool {
	appearance::detail::Json j {s};
	const auto text = [&](std::string& to) {
		std::string_view raw;
		bool escaped = false;
		return j.String(raw, escaped) && Unquote(raw, to);
	};
	const auto line = [&] {
		static constexpr std::string_view Keys[] = {"seq", "kind", "text", "name", "mode", "title", "badge", "priority", "banner"};
		appearance::detail::Seen<9> seen {Keys};
		Received r;
		const bool read = j.Members([&](std::string_view key, bool escaped) {
			switch (seen.Find(key, escaped)) {
			case 0: return j.Unsigned(r.seq);
			case 1: return text(r.kind);
			case 2: return text(r.text);
			case 3: return text(r.name);
			case 4: return text(r.mode);
			case 5: return text(r.title);
			case 6: return text(r.badge);
			case 7: return text(r.priority);
			case 8: return (r.banner = j.Word("true")) || j.Word("false");
			case -1: return j.Value();
			default: return false;
			}
		});
		if (!read || !seen.seen[0] || !seen.seen[1]) return false;
		const bool global = r.kind == "global", notice = r.kind == "notice", named = global || r.kind == "from" || r.kind == "to";
		if (named || notice || r.kind == "note") {
			if (r.text.empty() || seen.seen[3] != named || (named && !ValidName(r.name))) return false;
			if (global && r.mode != "softcore" && r.mode != "hardcore") return false;
			if (notice && r.priority != "info" && r.priority != "important" && r.priority != "urgent") return false;
		}
		out.lines.push_back(std::move(r));
		return true;
	};
	int members = 0;
	return j.Members([&](std::string_view key, bool escaped) {
		if (escaped || ++members > 1) return false;
		if (key == "ok") return out.ok = j.Word("true");
		if (key == "error") return text(out.error) && !out.error.empty();
		return key == "lines" && j.Elements(line);
	}) && members == 1 && j.End();
}

// ---- commands ----

enum class Verb : uint8_t { Whisper, Reply, Explain, Global, Countdown, Block, Unblock };
struct Command {
	const char* name;
	Verb verb;
};
// The long names are D2R's own, in English, Polish, Spanish and Portuguese. Its Whisper menu types "/whisper <character
// name> ", or no name at all, so those only explain: a character name can be another player's username.
inline constexpr Command Commands[] = {
	{"w", Verb::Whisper}, {"pm", Verb::Whisper}, {"r", Verb::Reply},
	{"reply", Verb::Reply}, {"odpisz", Verb::Reply}, {"responder", Verb::Reply},
	{"whisper", Verb::Explain}, {"szepnij", Verb::Explain}, {"susurrar", Verb::Explain}, {"sussurrar", Verb::Explain},
	{"g", Verb::Global}, {"global", Verb::Global}, {"countdown", Verb::Countdown}, {"block", Verb::Block}, {"unblock", Verb::Unblock}};

// ---- the link ----

// Lines to show together: one received message, or one local reason.
struct Shown {
	std::vector<std::string> lines;
	uint32_t colour = NoteColour;
	int64_t seq = 0;   // 0: local
	std::string from;  // the sender of a received whisper: the reply target once it is on screen
	std::string badge, banner;  // display id; the text of a notice that also shows as a toast (whisper_toast.h)
};

// None for a kind this build does not know: its seq is still acknowledged.
inline auto ToShow(Received r) -> Shown {
	Shown out {.seq = r.seq};
	if (r.kind == "from" || r.kind == "to") {
		out.lines = Split((r.kind == "from" ? "From " : "To ") + r.name + ": ", Plain(r.text));
		out.colour = WhisperColour;
		if (r.kind == "from") out.from = std::move(r.name);
	} else if (r.kind == "note") {
		out.lines = Split("", Plain(r.text));
	} else if (r.kind == "global") {
		const std::string prefix = std::string("[Global] ") + (r.mode == "hardcore" ? "[HC] " : "[SC] ") +
		                           std::string(appearance::TitleText(r.title)) + r.name + ": ";
		out.lines = Split(prefix, Unbracketed(Plain(r.text)));
		out.colour = GlobalColour;
		out.badge = std::move(r.badge);
	} else if (r.kind == "notice") {
		const std::string text = Plain(r.text);
		out.lines = Split("[System] ", text);
		out.colour = r.priority == "urgent" ? UrgentColour : NoticeColour;
		if (r.banner) out.banner = text;
	}
	return out;
}

enum class State : uint8_t { NoChat, SwitchedOff, NoPipe, Ready, Closed, SignedOut };

inline auto Reason(State state) noexcept -> const char* {
	switch (state) {
	case State::NoChat: return "Account whispers do not work with this game version yet. Use the website instead.";
	case State::SwitchedOff: return "Account whispers are switched off in the plugin settings (core-ui-off.txt).";
	case State::NoPipe: return "Account whispers work in League, started from the launcher.";
	case State::Closed: return "The launcher was closed. Start League from the launcher again to whisper.";
	case State::SignedOut: return "You signed out of the launcher. Sign in and start League again to whisper.";
	case State::Ready: break;
	}
	return "";
}

// The same for the commands of #3597.
inline auto GlobalReason(State state) noexcept -> const char* {
	switch (state) {
	case State::NoChat: return "Global chat, /block and /countdown do not work with this game version yet.";
	case State::SwitchedOff: return "Global chat, /block and /countdown are switched off in the plugin settings (core-ui-off.txt).";
	case State::NoPipe: return "Global chat, /block and /countdown work in League, started from the launcher.";
	case State::Closed: return "The launcher was closed. Start League from the launcher again.";
	case State::SignedOut: return "You signed out of the launcher. Sign in and start League again.";
	case State::Ready: break;
	}
	return "";
}
inline constexpr char UpdateLauncher[] = "Update the launcher to use global chat, /block and /countdown.";

class Link {
public:
	void Set(State state) noexcept {
		std::lock_guard lock(lock_);
		state_ = state;
	}

	auto Typed(const Command& command, std::string_view args, std::string id) -> std::string {
		if (command.verb == Verb::Explain) return "Type /w, then the player's PD2R username and your message.";
		if (command.verb == Verb::Whisper || command.verb == Verb::Reply) return Typed(command.verb == Verb::Reply, args, std::move(id));
		std::lock_guard lock(lock_);
		if (state_ != State::Ready) return GlobalReason(state_);
		if (old_) return UpdateLauncher;
		const std::string_view text = Trim(args);
		if (command.verb == Verb::Countdown) return Queue({"countdown", "", "Your /countdown command"});
		if (command.verb == Verb::Block || command.verb == Verb::Unblock) {
			const bool block = command.verb == Verb::Block;
			const std::string typed = block ? "/block" : "/unblock";
			const std::string_view name = Unquoted(text);
			if (name.empty()) return "Type " + typed + " and a PD2R username. Example: " + typed + " Ashveil";
			if (!ValidName(name)) return NotAName(name);
			return Queue({"block", R"(,"name":)" + Quote(name) + R"(,"blocked":)" + (block ? "true" : "false"), "Your " + typed + " command"});
		}
		if (text.empty()) return "Type /g and your message. /g off hides global chat, /g on shows it again.";
		if (text == "on" || text == "off")
			return Queue({"set_global", std::string(R"(,"on":)") + (text == "on" ? "true" : "false"), "Your /g " + std::string(text) + " command"});
		if (TooLong(text, GlobalChars, GlobalBytes)) return "That message is too long. Use up to 255 characters.";
		if (mode_ == ProgressMode::Unknown) return "Global chat is not ready yet. Try again in a moment.";
		return Queue({"global", R"(,"id":)" + Quote(id) + R"(,"mode":")" + ModeName() + R"(","text":)" + Quote(text), "Your global message"});
	}

	// The local character's mode; Unknown outside a game. Polls use version 2 only while it is known.
	void SetMode(ProgressMode mode) noexcept {
		std::lock_guard lock(lock_);
		mode_ = mode;
	}

	// Chat thread: a whisper or a reply. Empty: queued for the launcher. Otherwise the one local reason it was not.
	auto Typed(bool reply, std::string_view args, std::string id) -> std::string {
		std::lock_guard lock(lock_);
		if (state_ != State::Ready) return Reason(state_);
		std::string_view to = target_, text = Trim(args);
		if (reply) {
			if (text.empty()) return "Type /r and your message.";
			if (to.empty()) return "No one has whispered you yet.";
		} else {
			if (!ParseWhisper(args, to, text)) return "Type /w, then a PD2R username and your message. Example: /w Ashveil Is the ring still for sale?";
			if (!ValidName(to)) return NotAName(to);
		}
		if (TooLong(text)) return "That whisper is too long. Use up to 500 characters.";
		if (outbox_.size() >= MaxOutbox) return "Too many whispers are waiting. Not sent to " + std::string(to) + ".";
		outbox_.push_back({"send", R"(,"id":)" + Quote(id) + R"(,"to":)" + Quote(to) + R"(,"text":)" + Quote(text), "Your whisper to " + std::string(to)});
		return {};
	}

	void Say(std::string text) {
		std::lock_guard lock(lock_);
		SayLocked(std::move(text));
	}

	// Takes a reason back when it could not be scheduled; false when the UI thread already has it.
	auto Unsay(std::string_view text) -> bool {
		std::lock_guard lock(lock_);
		const auto it = std::find_if(mail_.rbegin(), mail_.rend(), [&](const Shown& s) { return s.seq == 0 && s.lines.front() == text; });
		if (it == mail_.rend()) return false;
		mail_.erase(std::next(it).base());
		return true;
	}

	// Worker thread: sends what was typed, then, in a game with nothing left to show, asks for new lines.
	// call(request, reply buffer, cap, gone) -> reply size.
	template <class F> void Step(bool inGame, F&& call) {
		const auto ask = [&](const std::string& request, Answer& answer, bool& gone) {
			const size_t n = request.size() <= MaxRequest ? call(std::string_view(request), reply_, sizeof(reply_), gone) : 0;
			return n != 0 && ParseAnswer({reply_, n}, answer);
		};
		for (;;) {
			Out out;
			{
				std::lock_guard lock(lock_);
				if (state_ != State::Ready) return;
				if (outbox_.empty()) break;
				out = outbox_.front();
			}
			Answer answer;
			bool gone = false;
			const bool whisper = out.op == "send";  // the only one an older launcher knows
			const bool heard = ask(R"({"op":")" + out.op + R"(","version":)" + (whisper && !new_ ? "1" : "2") + out.members + "}", answer, gone);
			std::lock_guard lock(lock_);
			if (gone || answer.error == "signed_out") return End(gone ? State::Closed : State::SignedOut, true);
			if (!heard && ++outbox_.front().tries < MaxTries) return;  // the same id again on the next step
			outbox_.pop_front();
			if (!heard) SayLocked("The launcher did not answer. " + out.what + " may not have been sent.");
			else if (!whisper && !new_ && answer.error == "bad_request") old_ = true, SayLocked(UpdateLauncher);
			else if (!answer.ok) SayLocked(out.what + (answer.error == "busy" ? " was not sent: too many are waiting." : " was not sent."));
		}
		int64_t ack = 0;
		std::string mode;  // empty: version 1
		{
			std::lock_guard lock(lock_);
			if (!inGame || !mail_.empty() || ack_ < seen_) return;
			ack = ack_;
			if (!old_ && mode_ != ProgressMode::Unknown) mode = ModeName();
		}
		Answer answer;
		bool gone = false;
		const bool heard = ask(R"({"op":"poll","version":)" + std::string(mode.empty() ? "1" : "2") + R"(,"ack":)" + std::to_string(ack) +
		                           (mode.empty() ? "" : R"(,"mode":")" + mode + '"') + "}", answer, gone);
		std::lock_guard lock(lock_);
		if (gone || answer.error == "signed_out") return End(gone ? State::Closed : State::SignedOut, false);
		if (heard && !mode.empty()) {
			if (answer.error.empty()) new_ = true;
			else if (answer.error == "bad_request") old_ = true, new_ = false;  // version 1 for the rest of the launch
		}
		for (auto& r : answer.lines) {
			if (r.seq <= seen_) continue;
			seen_ = r.seq;
			mail_.push_back(ToShow(std::move(r)));
		}
	}

	// UI thread: the next lines to show; Displayed once they are on screen.
	auto Take(Shown& out) -> bool {
		std::lock_guard lock(lock_);
		if (mail_.empty()) return false;
		out = std::move(mail_.front());
		mail_.pop_front();
		return true;
	}
	void Displayed(const Shown& shown) {
		std::lock_guard lock(lock_);
		ack_ = std::max(ack_, shown.seq);
		if (!shown.from.empty() && state_ == State::Ready) target_ = shown.from;
	}
	auto HasMail() noexcept -> bool {
		std::lock_guard lock(lock_);
		return !mail_.empty();
	}
	auto Current() noexcept -> State {
		std::lock_guard lock(lock_);
		return state_;
	}

private:
	struct Out {
		std::string op, members;  // members: after the version, with a leading comma
		std::string what;         // names it in a refusal
		int tries = 0;
	};
	auto Queue(Out out) -> std::string {
		if (outbox_.size() >= MaxOutbox) return "Too many messages are waiting. Try again in a moment.";
		outbox_.push_back(std::move(out));
		return {};
	}
	static auto NotAName(std::string_view name) -> std::string {  // a long one is not repeated
		return (name.size() <= 24 ? Plain(name) : "That") + " is not a PD2R username. They have 3 to 16 letters, digits, _ or -, and start with a letter.";
	}
	auto ModeName() const noexcept -> const char* { return mode_ == ProgressMode::Hardcore ? "hardcore" : "softcore"; }
	void SayLocked(std::string text) { mail_.push_back({{std::move(text)}, NoteColour, 0, {}}); }
	// The account's lines, sends and reply target go with it. Final: a pipe belongs to one launch and one account.
	void End(State state, bool say) {
		state_ = state;
		outbox_.clear();
		mail_.clear();
		target_.clear();
		if (say) SayLocked(Reason(state));
	}

	char reply_[MaxReply];  // the worker's only
	std::mutex lock_;
	State state_ = State::NoChat;
	std::deque<Out> outbox_;
	std::deque<Shown> mail_;
	std::string target_;
	ProgressMode mode_ = ProgressMode::Unknown;
	bool new_ = false, old_ = false;  // the launcher answered a version 2 poll; or it refused version 2
	int64_t seen_ = 0, ack_ = 0;  // the newest line received, and shown
};

}  // namespace pd2::whisper
