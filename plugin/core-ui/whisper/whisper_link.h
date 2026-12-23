// core-ui: account whispers (#3567) without the game: what the player typed, the launcher pipe's messages, the lines to
// show and the reply target. whisper.cpp runs it. Protocol and rules: docs/features/account-whispers.md.
#pragma once

#include "account_appearance.h"  // detail::Json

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

constexpr size_t MaxRequest = 4 * 1024, MaxReply = 16 * 1024;
constexpr size_t MaxChars = 500, MaxBytes = 2000;  // one message
constexpr size_t LineBytes = 280;                  // one chat line, prefix included
constexpr size_t MaxOutbox = 4;
constexpr int MaxTries = 3;
// D2R text colours. 2 is the green of the game's own FONTCOLOR_WHISPER; 8 is orange.
constexpr uint32_t WhisperColour = 2, NoteColour = 8;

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

// "Name message" or "\"Name\" message". The message keeps its own quotes and spaces. False without both parts.
constexpr auto ParseWhisper(std::string_view args, std::string_view& to, std::string_view& text) noexcept -> bool {
	args = Trim(args);
	const size_t space = args.find(' ');
	if (space == std::string_view::npos) return false;
	to = args.substr(0, space);
	if (to.size() > 2 && to.front() == '"' && to.back() == '"') to = to.substr(1, to.size() - 2);
	text = Trim(args.substr(space));
	return !text.empty();
}

inline auto TooLong(std::string_view text) noexcept -> bool {
	const auto chars = std::count_if(text.begin(), text.end(), [](char c) { return (static_cast<uint8_t>(c) & 0xc0) != 0x80; });
	return text.size() > MaxBytes || static_cast<size_t>(chars) > MaxChars;
}

// Player text as plain text: no control characters, and no U+00FF, which starts every D2R colour code.
inline auto Plain(std::string_view text) -> std::string {
	std::string out;
	for (size_t i = 0; i < text.size(); ++i) {
		const auto c = static_cast<uint8_t>(text[i]);
		const auto next = i + 1 < text.size() ? static_cast<uint8_t>(text[i + 1]) : uint8_t {0};
		if (c < 0x20 || c == 0x7f) out += ' ';
		else if (c == 0xc3 && next == 0xbf) out += 'y', ++i;
		else if (c == 0xc2 && next >= 0x80 && next < 0xa0) out += ' ', ++i;
		else if (c != 0xff) out += text[i];
	}
	return out;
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
	std::string kind, name, text;  // name: empty on a note
};
struct Answer {
	bool ok = false;
	std::string error;
	std::vector<Received> lines;
};

// One of {"ok":true}, {"error":"<code>"} and {"lines":[...]}: exact members, each once.
inline auto ParseAnswer(std::string_view s, Answer& out) -> bool {
	appearance::detail::Json j {s};
	const auto text = [&](std::string& to) {
		std::string_view raw;
		bool escaped = false;
		return j.String(raw, escaped) && Unquote(raw, to);
	};
	const auto line = [&] {
		static constexpr std::string_view Keys[] = {"seq", "kind", "text", "name"};
		appearance::detail::Seen<4> seen {Keys};
		Received r;
		const bool read = j.Members([&](std::string_view key, bool escaped) {
			switch (seen.Find(key, escaped)) {
			case 0: return j.Unsigned(r.seq);
			case 1: return text(r.kind);
			case 2: return text(r.text);
			case 3: return text(r.name) && ValidName(r.name);
			default: return false;
			}
		});
		const bool named = r.kind == "from" || r.kind == "to";
		if (!read || !seen.seen[0] || !seen.seen[2] || seen.seen[3] != named || (!named && r.kind != "note") || r.text.empty()) return false;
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

enum class Verb : uint8_t { Whisper, Reply, Explain };
struct Command {
	const char* name;
	Verb verb;
};
// The long names are D2R's own, in English, Polish, Spanish and Portuguese. Its Whisper menu types "/whisper <character
// name> ", or no name at all, so those only explain: a character name can be another player's username.
inline constexpr Command Commands[] = {
	{"w", Verb::Whisper}, {"pm", Verb::Whisper}, {"r", Verb::Reply},
	{"reply", Verb::Reply}, {"odpisz", Verb::Reply}, {"responder", Verb::Reply},
	{"whisper", Verb::Explain}, {"szepnij", Verb::Explain}, {"susurrar", Verb::Explain}, {"sussurrar", Verb::Explain}};

// ---- the link ----

// Lines to show together: one received message, or one local reason.
struct Shown {
	std::vector<std::string> lines;
	uint32_t colour = NoteColour;
	int64_t seq = 0;   // 0: local
	std::string from;  // the sender of a received whisper: the reply target once it is on screen
};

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

class Link {
public:
	void Set(State state) noexcept {
		std::lock_guard lock(lock_);
		state_ = state;
	}

	auto Typed(const Command& command, std::string_view args, std::string id) -> std::string {
		if (command.verb == Verb::Explain) return "Type /w, then the player's PD2R username and your message.";
		return Typed(command.verb == Verb::Reply, args, std::move(id));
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
			if (!ValidName(to))  // a long one is not repeated
				return (to.size() <= 24 ? Plain(to) : "That") + " is not a PD2R username. They have 3 to 16 letters, digits, _ or -, and start with a letter.";
		}
		if (TooLong(text)) return "That whisper is too long. Use up to 500 characters.";
		if (outbox_.size() >= MaxOutbox) return "Too many whispers are waiting. Not sent to " + std::string(to) + ".";
		outbox_.push_back({std::move(id), std::string(to), std::string(text)});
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
			const bool heard = ask(R"({"op":"send","version":1,"id":)" + Quote(out.id) + R"(,"to":)" + Quote(out.to) +
			                           R"(,"text":)" + Quote(out.text) + "}", answer, gone);
			std::lock_guard lock(lock_);
			if (gone || answer.error == "signed_out") return End(gone ? State::Closed : State::SignedOut, true);
			if (!heard && ++outbox_.front().tries < MaxTries) return;  // the same id again on the next step
			outbox_.pop_front();
			if (!heard) SayLocked("The launcher did not answer. Your whisper to " + out.to + " may not have been sent.");
			else if (!answer.ok) SayLocked("Your whisper to " + out.to + (answer.error == "busy" ? " was not sent: too many are waiting." : " was not sent."));
		}
		int64_t ack = 0;
		{
			std::lock_guard lock(lock_);
			if (!inGame || !mail_.empty() || ack_ < seen_) return;
			ack = ack_;
		}
		Answer answer;
		bool gone = false;
		ask(R"({"op":"poll","version":1,"ack":)" + std::to_string(ack) + "}", answer, gone);
		std::lock_guard lock(lock_);
		if (gone || answer.error == "signed_out") return End(gone ? State::Closed : State::SignedOut, false);
		for (auto& r : answer.lines) {
			if (r.seq <= seen_) continue;
			seen_ = r.seq;
			const std::string prefix = r.kind == "from" ? "From " + r.name + ": " : r.kind == "to" ? "To " + r.name + ": " : "";
			mail_.push_back({Split(prefix, Plain(r.text)), prefix.empty() ? NoteColour : WhisperColour, r.seq,
			                 r.kind == "from" ? std::move(r.name) : std::string()});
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
		std::string id, to, text;
		int tries = 0;
	};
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
	int64_t seen_ = 0, ack_ = 0;  // the newest line received, and shown
};

}  // namespace pd2::whisper
