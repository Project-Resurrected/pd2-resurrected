// Host self-check of core-ui's account whispers (#3567), global chat and notices (#3597): parsing, splitting, the pipe's
// messages, the link's states, the toast and the chat lookup. The real pipe client talks to a local pipe here; no launcher, no network, no game.
// With D2R_DUMP_140 set to a memory dump of the 1.4.0 image, the lookup also runs on that.
#define _CRT_SECURE_NO_WARNINGS
#include "pipe_client.h"
#include "whisper/whisper_chat.h"
#include "whisper/whisper_link.h"
#include "whisper/whisper_toast.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

using namespace pd2::whisper;

namespace {

int g_fail = 0;
void check(const char* name, bool ok) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	g_fail += ok ? 0 : 1;
}

struct Launcher {  // a scripted launcher: the requests it got, the replies it gives
	std::vector<std::string> asked, replies;
	bool gone = false;
	auto operator()(std::string_view request, char* out, size_t cap, bool& isGone) -> size_t {
		asked.emplace_back(request);
		isGone = gone;
		if (gone || replies.empty()) return 0;
		const std::string r = replies.front();
		replies.erase(replies.begin());
		std::memcpy(out, r.data(), std::min(cap, r.size()));
		return r.size();
	}
};

auto Has(std::string_view s, std::string_view part) -> bool { return s.find(part) != std::string_view::npos; }

void Text() {
	std::string_view to, text;
	check("/w Name message", ParseWhisper("  Bob_1  hello  there ", to, text) && to == "Bob_1" && text == "hello  there");
	check("the message keeps its quotes and backslashes", ParseWhisper(R"(Bob say "hi" \o/)", to, text) && text == R"(say "hi" \o/)");
	check("a quoted name", ParseWhisper(R"("Bob" "hi")", to, text) && to == "Bob" && text == R"("hi")");
	check("no message, no name", !ParseWhisper("Bob", to, text) && !ParseWhisper("Bob   ", to, text) && !ParseWhisper("", to, text));
	check("names", ValidName("Bob") && ValidName("A-_345678901234b") && !ValidName("Bo") && !ValidName("1Bob") && !ValidName("*Bob") &&
	                   !ValidName("A-_345678901234bc") && !ValidName("Bo\xc3\xa9"));
	check("500 characters or 2,000 bytes", !TooLong(std::string(500, 'a')) && TooLong(std::string(501, 'a')));
	std::string hangul;
	for (int i = 0; i < 300; ++i) hangul += "\xec\x95\x88";
	check("characters, not bytes, are counted", !TooLong(hangul));

	const auto lines = Split("From Bob: ", hangul);
	std::string joined;
	bool whole = lines.size() == 4;
	for (const auto& l : lines) {
		whole = whole && l.size() <= LineBytes && l.starts_with("From Bob: ") && (l.size() - 10) % 3 == 0;
		joined += l.substr(10);
	}
	check("long text splits between characters, each line with its prefix", whole && joined == hangul);
	std::string clef;
	for (int i = 0; i < 100; ++i) clef += "\xf0\x9d\x84\x9e";
	bool four = true;
	for (const auto& l : Split("x", clef)) four = four && (l.size() - 1) % 4 == 0;
	check("four-byte characters stay whole", four);
	check("short text is one line", Split("To Bob: ", "hi") == std::vector<std::string> {"To Bob: hi"} && Split("", std::string(280, 'a')).size() == 1);
	check("no colour codes, no control characters",
	      Plain("\xc3\xbf" "c1red \xff" "c2\n\x1b\xc2\x85 \xc3\xa9") == "yc1red c2    \xc3\xa9");
	check("nor U+E07E, the game's own colour code, or any private-use character",
	      Plain("\xee\x81\xbe" "1red \xee\x80\x80\xef\xa3\xbf" "end") == "1red end" && Plain("a\xee\x81") == "a");
	check("the characters beside them stay", Plain("\xed\x9f\xbf\xef\xa4\x80\xef\xbf\xbd") == "\xed\x9f\xbf\xef\xa4\x80\xef\xbf\xbd");
	const auto shown = ToShow({.seq = 1, .kind = "from", .name = "Bob", .text = "\xee\x81\xbe" "1Server restart"});
	check("so another player's whisper cannot change the colour of its line",
	      shown.lines == std::vector<std::string> {"From Bob: 1Server restart"});
	check("whispers are the game's FONTCOLOR_WHISPER green, reasons are not", WhisperColour == 2 && NoteColour == 8);
}

void Messages() {
	std::string out;
	check("quoting", Quote("a\"b\\c\n") == R"("a\"b\\c\u000a")");
	check("escapes", Unquote(R"(\"\\\/\n\u0041\u00e9\uc548\ud834\udd1e)", out) && out == "\"\\/\nA\xc3\xa9\xec\x95\x88\xf0\x9d\x84\x9e");
	check("half a pair is refused", !Unquote(R"(\ud834)", out) && !Unquote(R"(\udd1e)", out) && !Unquote(R"(\ud834\u0041)", out));
	const auto reads = [](std::string_view s) {
		Answer a;
		return ParseAnswer(s, a);
	};
	check("answers", reads(R"({"ok":true})") && reads(R"({"error":"busy"})") && reads(R"({"lines":[]})") &&
	                     reads(R"({"lines":[{"kind":"from","name":"Bob","seq":1,"text":"hi"},{"kind":"note","seq":2,"text":"x"}]})"));
	bool strict = true;
	for (const char* bad : {
	         R"({})", R"({"ok":false})", R"({"ok":true,"x":1})", R"({"ok":true,"ok":true})", R"([])", R"({"error":""})", R"({"lines":[]} x)",
	         R"({"lines":[{"kind":"from","seq":1,"text":"hi"}]})", R"({"lines":[{"kind":"note","name":"Bob","seq":1,"text":"hi"}]})",
	         R"({"lines":[{"kind":"from","name":"B b","seq":1,"text":"hi"}]})", R"({"lines":[{"kind":"other","text":"hi"}]})",
	         R"({"lines":[{"kind":"note","seq":1,"text":"hi","x":}]})", R"({"lines":[{"kind":"note","seq":1,"seq":2,"text":"hi"}]})",
	         R"({"lines":[{"kind":"note","seq":-1,"text":"hi"}]})", R"({"lines":[{"kind":"note","text":"hi"}]})",
	         R"({"lines":[{"kind":"global","name":"Bob","seq":1,"text":"hi"}]})", R"({"lines":[{"kind":"global","mode":"softcore","seq":1,"text":"hi"}]})",
	         R"({"lines":[{"kind":"notice","seq":1,"text":"hi"}]})", R"({"lines":[{"kind":"notice","banner":1,"priority":"info","seq":1,"text":"hi"}]})"})
		strict = strict && !reads(bad);
	check("anything else is refused", strict);
	Answer newer;
	check("unknown kinds and members are skipped", ParseAnswer(R"({"lines":[{"seq":1,"kind":"party","members":3,"open":true},{"seq":2,"kind":"note","text":"x","link":"y"}]})", newer) &&
	                                                   newer.lines.size() == 2 && ToShow(newer.lines[0]).lines.empty() && ToShow(newer.lines[1]).lines[0] == "x");
}

// Global chat and notices as shown.
void Public() {
	const auto shown = [](std::string_view line) {
		Answer a;
		return ParseAnswer(R"({"lines":[)" + std::string(line) + "]}", a) && a.lines.size() == 1 ? ToShow(a.lines[0]) : Shown {};
	};
	auto s = shown(R"({"seq":1,"kind":"global","name":"Ashveil","mode":"hardcore","title":"genesis_founder","badge":"member_2","text":"hi"})");
	check("global line: mode, title, name, badge and its own colour", s.lines == std::vector<std::string> {"[Global] [HC] [Genesis Founder] Ashveil: hi"} &&
	                                                                      s.badge == "member_2" && s.colour == GlobalColour && s.from.empty() && s.banner.empty());
	s = shown(R"({"seq":1,"kind":"global","name":"Bob","mode":"softcore","title":"new_title","text":"hi"})");
	check("an unknown title shows nothing", s.lines == std::vector<std::string> {"[Global] [SC] Bob: hi"});
	s = shown(R"({"seq":1,"kind":"global","name":"Bob","mode":"softcore","text":")" + std::string(250, 'a') + R"( [System] The server closes. \u00ffc1[Global] [HC] Zoe: hi"})");
	bool own = s.lines.size() == 2;
	for (const auto& l : s.lines)
		own = own && l.starts_with("[Global] [SC] Bob: ") && l.find('[', 14) == std::string::npos && !Has(l, "\xc3\xbf");
	check("a player's text never looks like a system line, in any part", own);
	s = shown(R"({"seq":1,"kind":"notice","priority":"info","banner":false,"text":"Hello."})");
	check("notice", s.lines == std::vector<std::string> {"[System] Hello."} && s.colour == NoticeColour && s.banner.empty());
	s = shown(R"({"seq":1,"kind":"notice","priority":"important","banner":true,"text":"Soon."})");
	check("important: gold, with a toast", s.colour == NoticeColour && s.banner == "Soon.");
	s = shown(R"({"seq":1,"kind":"notice","priority":"urgent","banner":true,"text":")" + std::string(400, 'b') + R"("})");
	check("urgent: red, one prefix per part", s.colour == UrgentColour && s.lines.size() == 2 && s.lines[1].starts_with("[System] b"));

	const std::string exact(ToastChars, 'a');
	check("a toast of 56 characters is whole", Short(exact) == exact && Short("Soon.") == "Soon.");
	check("a longer one ends at a word", Short("Maintenance starts in 1 minute. Leave your game now. Everything is saved.") == "Maintenance starts in 1 minute. Leave your game now..." &&
	                                         Short("Maintenance starts in 30 minutes, so finish your game before then.") == "Maintenance starts in 30 minutes, so finish your game...");
	std::string hangul;
	for (size_t i = 0; i < ToastChars + 1; ++i) hangul += "\xec\x95\x88";
	check("or between characters", Short(hangul) == hangul.substr(0, (ToastChars - 3) * 3) + "..." && Short(exact + "a") == std::string(ToastChars - 3, 'a') + "...");

	Toast toast;
	const Toast::Time start = std::chrono::steady_clock::now();
	const auto tick = [&](int ms) { return toast.Tick(start + std::chrono::milliseconds(ms)); };
	check("no toast, nothing to do", !tick(0));
	toast.Push("one", false);
	toast.Push("two", true);
	auto f = tick(0);
	check("a toast starts unseen", f && f->text == "one" && !f->urgent && f->alpha == 0 && !f->last);
	float before = 0;
	bool smooth = true;
	for (int ms = 10; ms < 4000; ms += 10) {
		f = tick(ms);
		smooth = smooth && f && f->text.empty() && !f->last && (ms < 2000 ? f->alpha >= before : f->alpha <= before) &&
		         f->alpha - before < 0.05f && before - f->alpha < 0.05f && (ms < 350 || ms > 3350 || f->alpha == 1);
		before = f ? f->alpha : 0;
	}
	check("fades in, stays, fades out", smooth && before < 0.01f);
	f = tick(4000);
	check("and is gone after four seconds", f && f->last && f->alpha == 0);
	f = tick(4010);
	check("the next one follows", f && f->text == "two" && f->urgent && !f->last);
	toast.Push("three", false);
	toast.Clear();
	f = tick(5000);
	check("leaving the game ends them", f && f->last && !tick(5010));
}

auto Cmd(std::string_view name) -> const Command& {
	return *std::find_if(std::begin(Commands), std::end(Commands), [&](const auto& c) { return name == c.name; });
}

void Global() {
	const auto asks = [](std::string_view name, const char* args) {  // the request a typed command makes, or the reason it makes none
		Link link;
		Launcher pipe;
		link.Set(State::Ready);
		link.SetMode(ProgressMode::Hardcore);
		const auto reason = link.Typed(Cmd(name), args, "id");
		link.Step(false, pipe);
		return reason.empty() && pipe.asked.size() == 1 ? pipe.asked[0] : "!" + reason;
	};
	check("/g and /global send the message", asks("g", " hi there ") == R"({"op":"global","version":2,"id":"id","mode":"hardcore","text":"hi there"})" && asks("global", "hi there") == asks("g", "hi there"));
	check("/g on and /g off switch", asks("g", "on") == R"({"op":"set_global","version":2,"on":true})" && asks("g", " off ") == R"({"op":"set_global","version":2,"on":false})");
	check("/g on the way is a message", Has(asks("g", "on the way"), R"("text":"on the way")") && Has(asks("g", "offer"), R"("op":"global")"));
	check("/countdown", asks("countdown", "") == R"({"op":"countdown","version":2})");
	check("/block and /unblock", asks("block", "Bob") == R"({"op":"block","version":2,"name":"Bob","blocked":true})" && asks("unblock", R"("Bob")") == R"({"op":"block","version":2,"name":"Bob","blocked":false})");
	check("their usage lines", Has(asks("g", " "), "!Type /g") && Has(asks("block", ""), "!Type /block") && Has(asks("unblock", ""), "!Type /unblock") && Has(asks("block", "Bob now"), "not a PD2R username"));
	check("255 characters", asks("g", std::string(255, 'a').c_str())[0] == '{' && Has(asks("g", std::string(256, 'a').c_str()), "too long"));

	int said = 0;
	for (const auto state : {State::NoChat, State::SwitchedOff, State::NoPipe, State::Closed, State::SignedOut})
		for (const char* name : {"g", "global", "countdown", "block", "unblock"}) {
			Link link;
			link.Set(state);
			said += link.Typed(Cmd(name), "Bob", "id") == GlobalReason(state) && *GlobalReason(state);
		}
	check("each state has its reason", said == 25);
	{
		Link link;
		link.Set(State::Ready);
		check("no global message without the character's mode", Has(link.Typed(Cmd("g"), "hi", "id"), "not ready") && link.Typed(Cmd("countdown"), "", "id").empty());
	}

	uint8_t save[0x15] {0x55, 0xaa, 0x55, 0xaa, 0x69};
	const auto mode = [&](uint8_t status) { return save[0x14] = status, pd2::persistence::ModeFromSave(save); };
	check("the mode in a save header", mode(0x20) == ProgressMode::Softcore && mode(0x24) == ProgressMode::Hardcore &&
	                                       pd2::persistence::ModeFromSave({save, 0x14}) == ProgressMode::Unknown);

	Shown shown;
	Link link;
	Launcher pipe;
	link.Set(State::Ready);
	link.SetMode(ProgressMode::Softcore);
	pipe.replies = {R"({"lines":[{"seq":7,"kind":"party"},{"seq":8,"kind":"notice","priority":"urgent","banner":true,"text":"x"}]})", R"({"ok":true})", R"({"error":"busy"})", R"({"lines":[]})"};
	link.Step(true, pipe);
	check("version 2 poll", pipe.asked == std::vector<std::string> {R"({"op":"poll","version":2,"ack":0,"mode":"softcore"})"});
	while (link.Take(shown)) link.Displayed(shown);
	link.Typed(false, "Bob hi", "id-1");
	link.Typed(Cmd("g"), "hi", "id-2");
	link.Step(true, pipe);
	check("then whispers use version 2 too", pipe.asked.size() == 3 && pipe.asked[1] == R"({"op":"send","version":2,"id":"id-1","to":"Bob","text":"hi"})");
	check("a refused global message is said once", link.Take(shown) && shown.lines[0] == "Your global message was not sent: too many are waiting." && !link.Take(shown));
	link.Step(true, pipe);
	check("lines of an unknown kind are acknowledged", pipe.asked.size() == 4 && Has(pipe.asked[3], R"("ack":8)"));

	Link old;  // a launcher that only knows version 1
	old.Set(State::Ready);
	old.SetMode(ProgressMode::Softcore);
	pipe = {};
	pipe.replies = {R"({"error":"bad_request"})", R"({"error":"bad_request"})", R"({"lines":[{"kind":"from","name":"Zoe","seq":1,"text":"one"}]})", R"({"ok":true})"};
	old.Typed(Cmd("g"), "hi", "id");
	old.Step(false, pipe);
	check("a command before the first poll finds out", old.Take(shown) && shown.lines[0] == UpdateLauncher && old.Typed(Cmd("countdown"), "", "id") == UpdateLauncher);
	Link poll;
	poll.Set(State::Ready);
	poll.SetMode(ProgressMode::Softcore);
	poll.Step(true, pipe);
	poll.Step(true, pipe);
	check("version 1 after a refused poll", pipe.asked.size() == 3 && pipe.asked[2] == R"({"op":"poll","version":1,"ack":0})" && poll.Take(shown) && shown.lines[0] == "From Zoe: one");
	poll.Displayed(shown);
	check("whispers go on, new commands ask for an update", poll.Typed(true, "yes", "id").empty() && poll.Typed(Cmd("g"), "hi", "id") == UpdateLauncher);
	poll.Step(false, pipe);
	check("in version 1", Has(pipe.asked.back(), R"({"op":"send","version":1,)"));
}

void Flow() {
	Shown shown;
	{
		Link off;
		check("no chat, no pipe: a local reason, nothing queued", Has(off.Typed(false, "Bob hi", "id"), "game version"));
		off.Set(State::SwitchedOff);
		check("switched off says so", Has(off.Typed(false, "Bob hi", "id"), "switched off") && !Has(off.Typed(false, "Bob hi", "id"), "version"));
		off.Set(State::NoPipe);
		Launcher none;
		check("Standard: the reason names League", Has(off.Typed(true, "hi", "id"), "League"));
		off.Step(true, none);
		check("and no pipe call", none.asked.empty());
	}
	Link link;
	Launcher pipe;
	link.Set(State::Ready);
	check("/r before any whisper", Has(link.Typed(true, "hi", "id"), "No one"));
	check("usage lines", Has(link.Typed(false, "Bob", "id"), "Type /w") && Has(link.Typed(true, " ", "id"), "Type /r") &&
	                         link.Typed(false, "", "id") == "Type /w, then a PD2R username and your message. Example: /w Ashveil Is the ring still for sale?");
	int explained = 0;
	std::string sent;
	for (const auto& c : Commands) {
		Link fresh;
		Launcher asked;
		fresh.Set(State::Ready);
		for (const char* args : {"Bob hi", " hi there", ""})
			explained += fresh.Typed(c, args, "id") == "Type /w, then the player's PD2R username and your message.";
		fresh.Step(false, asked);
		if (!asked.asked.empty()) sent += std::string(c.name) + " ";
	}
	check("D2R's own four whisper names only explain", explained == 4 * 3);
	check("only /w and /pm send to a typed name", sent == "w pm countdown ");
	check("a malformed name is named", link.Typed(false, "Foo! hi", "id") == "Foo! is not a PD2R username. They have 3 to 16 letters, digits, _ or -, and start with a letter." &&
	                                       link.Typed(false, "\xc3\xbf" "c1Foo hi", "id").starts_with("yc1Foo is not") && link.Typed(false, std::string(200, 'x') + " hi", "id").starts_with("That is not"));
	link.Say("first");
	link.Say("second");
	check("an unscheduled reason is taken back once", link.Unsay("second") && !link.Unsay("second") && link.Take(shown) && shown.lines[0] == "first" && !link.Unsay("first"));
	check("queued", link.Typed(false, R"(Bob a "b" \c)", "id-1").empty());
	link.Step(false, pipe);  // no answer
	link.Step(false, pipe);
	pipe.replies = {R"({"ok":true})"};
	link.Step(false, pipe);
	check("retried with the same id until answered, and no poll outside a game",
	      pipe.asked.size() == 3 && pipe.asked[0] == pipe.asked[2] &&
	          pipe.asked[0] == R"({"op":"send","version":1,"id":"id-1","to":"Bob","text":"a \"b\" \\c"})" && !link.Take(shown));

	pipe = {};
	pipe.replies = {R"({"lines":[{"kind":"from","name":"Zoe","seq":3,"text":"one"},{"kind":"to","name":"Bob","seq":4,"text":"two"}]})"};
	link.Step(true, pipe);
	link.Step(true, pipe);
	check("one poll until its lines are on screen", pipe.asked == std::vector<std::string> {R"({"op":"poll","version":1,"ack":0})"});
	check("incoming line", link.Take(shown) && shown.lines == std::vector<std::string> {"From Zoe: one"} && shown.colour == WhisperColour);
	check("no reply target before it shows", Has(link.Typed(true, "x", "id"), "No one"));
	link.Displayed(shown);
	check("own line", link.Take(shown) && shown.lines == std::vector<std::string> {"To Bob: two"} && shown.colour == WhisperColour);
	link.Displayed(shown);
	check("/r goes to the last player shown", link.Typed(true, "back", "id-2").empty());
	pipe = {};
	pipe.replies = {R"({"error":"busy"})", R"({"lines":[{"kind":"note","seq":4,"text":"again"}]})"};
	link.Step(true, pipe);
	check("a full launcher queue is said once", link.Take(shown) && Has(shown.lines[0], "too many") && shown.colour == NoteColour && !link.Take(shown));
	link.Step(true, pipe);
	check("then the poll acknowledges both lines", pipe.asked.size() == 2 && Has(pipe.asked[0], R"("to":"Zoe")") && Has(pipe.asked[1], R"("ack":4)"));
	check("a repeated line does not show again", !link.Take(shown));

	pipe = {};
	pipe.replies = {R"({"lines":[{"kind":"from","name":"Zoe","seq":5,"text":")" + std::string(600, 'a') + R"("}]})"};
	link.Step(true, pipe);
	check("every part of a long whisper has its colour", link.Take(shown) && shown.lines.size() == 3 && shown.colour == WhisperColour && !link.Take(shown));

	link.Typed(false, "Bob lost", "id-3");
	pipe = {};
	for (int i = 0; i < MaxTries; ++i) link.Step(false, pipe);
	check("no answer at all is said once", pipe.asked.size() == MaxTries && link.Take(shown) && Has(shown.lines[0], "did not answer") && !link.Take(shown));
	for (size_t i = 0; i < MaxOutbox; ++i) link.Typed(false, "Bob x", "id");
	check("the outbox is bounded", Has(link.Typed(false, "Bob x", "id"), "Too many"));

	pipe = {};
	pipe.replies = {R"({"error":"signed_out"})"};
	link.Step(true, pipe);
	check("sign-out clears the queue", pipe.asked.size() == 1 && link.Current() == State::SignedOut && link.Take(shown) &&
	                                       Has(shown.lines[0], "signed out") && !link.Take(shown));
	check("and the reply target, for good", Has(link.Typed(true, "secret", "id"), "signed out"));
	link.Step(true, pipe);
	check("and never calls again", pipe.asked.size() == 1);

	Link closed;
	closed.Set(State::Ready);
	pipe = {};
	pipe.gone = true;
	closed.Step(true, pipe);
	check("a closed launcher", closed.Current() == State::Closed && !closed.HasMail() && Has(closed.Typed(false, "Bob x", "id"), "launcher was closed"));
}

void Pipes() {
	wchar_t path[128];
	check("pipe names", pd2::pipe::Path("pd2r-chat-0123456789abcdef", "pd2r-chat-", path) && std::wstring(path) == L"\\\\.\\pipe\\pd2r-chat-0123456789abcdef" &&
	                        !pd2::pipe::Path("pd2r-chat-short", "pd2r-chat-", path) && !pd2::pipe::Path("pd2r-chat-0123456789abcd\\x", "pd2r-chat-", path) &&
	                        !pd2::pipe::Path("pd2r-presentation-0123456789abcdef", "pd2r-chat-", path));
	const std::string name = "pd2r-chat-check-" + std::to_string(GetCurrentProcessId()) + "-0123456789";
	pd2::pipe::Path(name, "pd2r-chat-", path);
	char reply[MaxReply];
	bool gone = false;
	check("a missing pipe is gone", pd2::pipe::Call(path, "x", 1, reply, sizeof(reply), &gone) == 0 && gone);
	HANDLE server = CreateNamedPipeW(path, PIPE_ACCESS_DUPLEX, PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT, 1, MaxReply, MaxRequest, 0, nullptr);
	std::string got;
	std::thread serve([&] {
		for (const size_t size : {MaxReply, MaxReply + 1}) {  // the largest reply, then one too large
			ConnectNamedPipe(server, nullptr);
			char in[MaxRequest];
			DWORD n = 0;
			ReadFile(server, in, sizeof(in), &n, nullptr);
			got.assign(in, n);
			const std::string out(size, 'r');
			WriteFile(server, out.data(), static_cast<DWORD>(out.size()), &n, nullptr);
			ReadFile(server, in, 1, &n, nullptr);
			DisconnectNamedPipe(server);
		}
	});
	const std::string request(MaxRequest, 'q');
	const DWORD size = pd2::pipe::Call(path, request.data(), static_cast<DWORD>(request.size()), reply, sizeof(reply), &gone);
	check("4 KB out, 16 KB back", size == MaxReply && got == request);
	check("a larger reply fails, but the pipe is not gone", pd2::pipe::Call(path, "x", 1, reply, sizeof(reply), &gone) == 0 && !gone);
	serve.join();
	CloseHandle(server);
}

// A small image with one executable section, holding both sites.
struct Image {
	static constexpr size_t Size = 0x3000, Push = 0x1100, Getter = 0x1200, Call = 0x1300;
	uint8_t* base = static_cast<uint8_t*>(VirtualAlloc(nullptr, Size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
	Image() {
		auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
		dos->e_magic = IMAGE_DOS_SIGNATURE;
		dos->e_lfanew = 0x80;
		auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + 0x80);
		nt->Signature = IMAGE_NT_SIGNATURE;
		nt->FileHeader.NumberOfSections = 1;
		nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
		nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
		nt->OptionalHeader.SizeOfImage = Size;
		// The scanner steps back only onto a function start listed in .pdata.
		nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION] = {0x2000, sizeof(RUNTIME_FUNCTION)};
		reinterpret_cast<RUNTIME_FUNCTION*>(base + 0x2000)->BeginAddress = Push;
		auto* section = IMAGE_FIRST_SECTION(nt);
		section->VirtualAddress = 0x1000;
		section->Misc.VirtualSize = 0x1000;
		section->SizeOfRawData = 0x1000;
		section->Characteristics = IMAGE_SCN_CNT_CODE | IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ;
		Put(Push, "4c 8b dc 45 88 4b 20 45 89 43 18 55 53 56 57 41 55 41 57 49 8d ab 08 fd ff ff 48 81 ec c8 03 00 00");
		Put(Call, "48 8b cb e8 00 00 00 00 e8 00 00 00 00 c6 80 f0 3a 0c 00 01 eb 78 48 8d 4d af 48 c7 45");
		const auto rel = static_cast<int32_t>(Getter) - static_cast<int32_t>(Call + 13);
		std::memcpy(base + Call + 9, &rel, sizeof(rel));
	}
	~Image() { VirtualFree(base, 0, MEM_RELEASE); }
	void Put(size_t at, const char* hex) {
		for (const char* c = hex; *c; c += c[2] ? 3 : 2) base[at++] = static_cast<uint8_t>(std::strtol(c, nullptr, 16));
	}
	auto At() const -> uint64_t { return reinterpret_cast<uint64_t>(base); }
};

void Lookup() {
	Chat chat;
	{
		Image image;
		check("both sites are found", chat.Find(image.At()) == nullptr && chat.Ready() && PushSite.rva == Image::Push && StoreSite.rva == Image::Getter);
		image.Put(Image::Push, "e9 11 22 33 44");
		check("also with core-rules' hook on the entry", chat.Find(image.At()) == nullptr && PushSite.rva == Image::Push);
		image.Put(Image::Push, "ff 25 00 00 00 00 11 22 33 44 55 66 77 88");
		check("and with a 14-byte hook", chat.Find(image.At()) == nullptr && PushSite.rva == Image::Push);
	}
	{
		Image image;
		image.Put(Image::Push + 20, "00 00");
		check("no push: chat is off", chat.Find(image.At()) == PushSite.name && !chat.Ready());
		chat.Show("nothing happens", WhisperColour);
	}
	{
		Image image;
		image.Put(Image::Call + 13, "00 00");
		check("no store call: chat is off", chat.Find(image.At()) == StoreSite.name && !chat.Ready());
	}
	{
		Image image;
		std::memcpy(image.base + 0x1800, image.base + Image::Call, 32);
		check("two store calls: chat is off", chat.Find(image.At()) != nullptr && !chat.Ready());
	}

	const char* path = std::getenv("D2R_DUMP_140");
	if (!path || !*path) {
		std::printf("skip  D2R_DUMP_140 is not set: the pinned build was not checked\n");
		return;
	}
	FILE* file = std::fopen(path, "rb");
	check("the dump opens", file != nullptr);
	if (!file) return;
	std::fseek(file, 0, SEEK_END);
	const auto size = static_cast<size_t>(std::ftell(file));
	std::fseek(file, 0, SEEK_SET);
	auto* image = static_cast<uint8_t*>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
	const bool read = image && std::fread(image, 1, size, file) == size;
	std::fclose(file);
	check("the dump reads", read);
	if (!read) return;
	const auto found = [&] {
		uint32_t flag = 0;
		const bool ok = chat.Find(reinterpret_cast<uint64_t>(image)) == nullptr;
		if (ok) std::memcpy(&flag, reinterpret_cast<const void*>(FlagSite.address), sizeof(flag));
		return ok && PushSite.rva == 0x8617d0 && StoreSite.rva == 0x85e5c0 && flag == 0xc3af0;
	};
	check("pinned build: push, store and flag", found());
	static constexpr uint8_t Hook[] = {0xe9, 0xc0, 0xed, 0x77, 0xff};  // as read from a running game with core-rules
	std::memcpy(image + 0x8617d0, Hook, sizeof(Hook));
	check("pinned build with core-rules' hook", found());
	VirtualFree(image, 0, MEM_RELEASE);
}

}  // namespace

int main() {
	Text();
	Messages();
	Public();
	Flow();
	Global();
	Pipes();
	Lookup();
	std::printf("%d failed\n", g_fail);
	return g_fail ? 1 : 0;
}
