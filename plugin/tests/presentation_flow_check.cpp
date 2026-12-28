// Verified presentation flow (#3540), simulated end to end in one process. A local service signs with a throwaway test
// key and answers over real named pipes; the production Companion, Guest, HostSession, Relays and AccountRefresh run
// as the plugin runs them, and the host, two guests and a late joiner pass their messages by hand. Simulated: no game,
// no network, no launcher; the slot binding to game memory (lan_identity.cpp) is not exercised here.
#define NOMINMAX
#include <windows.h>

#include "cosmetics/presentation_link.h"
#include "cosmetics/chat_rows.h"
#include "cosmetics/choices.h"
#include "cosmetics/portal.h"
#include "maps/entrance_look.h"

#include <atomic>
#include <cstring>
#include <initializer_list>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>

using namespace pd2::presentation;
using pd2::persistence::FootstepsChoice;

namespace {

int failures = 0;
void check(const char* label, bool ok) {
	if (!ok) {
		std::printf("FAIL %s\n", label);
		++failures;
	}
}

auto Encode(const uint8_t* data, size_t size) -> std::string {
	static constexpr char Alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
	std::string out;
	uint32_t acc = 0;
	int bits = 0;
	for (size_t i = 0; i < size; ++i) {
		acc = (acc << 8) | data[i];
		for (bits += 8; bits >= 6; bits -= 6) out += Alphabet[(acc >> (bits - 6)) & 63];
	}
	if (bits) out += Alphabet[(acc << (6 - bits)) & 63];
	return out;
}

std::atomic<int64_t> g_now {1800000000};

// The simulated account service: mints tokens, signs presentations and grants, answers grant reads.
struct Service {
	uint8_t secret[64], pub[32];
	std::string pubText;
	Key key;
	Trust trust;
	std::mutex lock;
	int minted = 0;
	std::string looks = R"("angelic_footprints")";
	int64_t lifetime = 600, backdate = 0, sameIssued = -1;  // sameIssued >= 0: every presentation is issued then
	int delayMs = 0;
	bool oversize = false, busy = false;  // busy: no game token
	int opens = 0;
	std::string grant = "null";
	std::string lastPresent, lastOp;
	int presents = 0, closes = 0;

	Service() {
		uint8_t seed[32];
		for (auto& b : seed) b = 42;
		crypto_ed25519_key_pair(secret, pub, seed);
		pubText = Encode(pub, sizeof(pub));
		key = {"flow-test-1", pubText};
		trust = {"test", &key, 1};
	}
	auto Mint(const char* kind) -> std::string {
		char token[48];
		std::snprintf(token, sizeof(token), "%s-token-%08d", kind, ++minted);
		return token;
	}
	auto Sign(const std::string& game, const std::string& player, const std::string& name, int64_t issued,
	          const std::string& title = "genesis_founder", const std::string& badge = "member_2") -> std::string {
		const std::string body = "{\"badge\":\"" + badge + "\",\"binding\":{\"game\":\"" + game + "\",\"player\":\"" + player +
		                         "\"},\"character\":\"" + name + "\",\"expires_at\":" + std::to_string(issued + lifetime) +
		                         ",\"issued_at\":" + std::to_string(issued) + ",\"looks\":[" + looks +
		                         "],\"title\":\"" + title + "\",\"version\":1}";
		return Prove("pd2r-presentation-v1", body);
	}
	// entries: compact grant looks; badge: an entry or null
	auto Grant(int revision, int64_t issued, const std::string& entries, const std::string& badge = "null") const -> std::string {
		return Prove("resurrected-grant-v1", "{\"badge\":" + badge + ",\"device\":\"" + std::string(85, 'A') + "A\",\"issued_at\":" +
		                                  std::to_string(issued) + ",\"looks\":[" + entries + "],\"revision\":" + std::to_string(revision) +
		                                  ",\"title\":{\"id\":\"genesis_founder\",\"until\":null},\"version\":1}");
	}
	auto Prove(const std::string& domain, const std::string& body) const -> std::string {
		const std::string text = domain + " test flow-test-1\n" + body;
		uint8_t sig[64];
		crypto_ed25519_sign(sig, secret, reinterpret_cast<const uint8_t*>(text.data()), text.size());
		return body.substr(0, body.size() - 1) + ",\"proof\":\"flow-test-1." + Encode(sig, sizeof(sig)) + "\"}";
	}
	static auto Field(const std::string& request, const std::string& name) -> std::string {
		const std::string key = "\"" + name + "\":\"";
		const size_t at = request.find(key);
		if (at == std::string::npos) return {};
		const size_t start = at + key.size();
		return request.substr(start, request.find('"', start) - start);
	}
	auto Answer(const std::string& request) -> std::string {
		int delay;
		std::string reply;
		{
			std::lock_guard l(lock);
			delay = delayMs;
			lastOp = Field(request, "op");
			if (lastOp == "game_open") {
				++opens;
				reply = busy ? std::string(R"({"error":"busy"})") : "{\"game\":\"" + Mint("game") + "\",\"expires_at\":" + std::to_string(g_now + 3600) + ",\"extra\":[1]}";
			} else if (lastOp == "game_close") {
				++closes;
				reply = "{}";
			} else if (lastOp == "grant") {
				reply = grant;
			} else if (lastOp == "presentation") {
				++presents;
				lastPresent = request;
				std::string player = Field(request, "player");
				if (player.empty()) player = Mint("join");
				const int64_t issued = sameIssued >= 0 ? sameIssued : g_now - backdate;
				reply = oversize ? std::string(MaxText + 10, ' ') : Sign(Field(request, "game"), player, Field(request, "character"), issued);
			}
		}
		if (delay) std::this_thread::sleep_for(std::chrono::milliseconds(delay));
		return reply;
	}
};

Service g_service;

// One pipe server per role, as a companion would be: message mode, same user, local only.
class FakeCompanion {
public:
	explicit FakeCompanion(std::string name) : name_(std::move(name)) {
		path_ = L"\\\\.\\pipe\\" + std::wstring(name_.begin(), name_.end());
		HANDLE first = Instance();  // listening before any client can try
		thread_ = std::thread([this, first] { Serve(first); });
	}
	~FakeCompanion() {
		stop_ = true;
		const HANDLE poke = CreateFileW(path_.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
		if (poke != INVALID_HANDLE_VALUE) CloseHandle(poke);
		thread_.join();
	}
	const std::string& Name() const { return name_; }

private:
	auto Instance() -> HANDLE {
		return CreateNamedPipeW(path_.c_str(), PIPE_ACCESS_DUPLEX,
		                        PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
		                        PIPE_UNLIMITED_INSTANCES, 4096, 4096, 0, nullptr);
	}
	void Serve(HANDLE next) {
		while (!stop_) {
			const HANDLE pipe = next;
			if (pipe == INVALID_HANDLE_VALUE) return;
			if (ConnectNamedPipe(pipe, nullptr) || GetLastError() == ERROR_PIPE_CONNECTED) {
				char request[512];
				DWORD got = 0;
				if (!stop_ && ReadFile(pipe, request, sizeof(request), &got, nullptr)) {
					const std::string reply = g_service.Answer({request, got});
					DWORD sent = 0;
					WriteFile(pipe, reply.data(), static_cast<DWORD>(reply.size()), &sent, nullptr);
					FlushFileBuffers(pipe);
				}
			}
			next = stop_ ? INVALID_HANDLE_VALUE : Instance();  // the next instance listens before this one closes
			DisconnectNamedPipe(pipe);
			CloseHandle(pipe);
		}
		if (next != INVALID_HANDLE_VALUE) CloseHandle(next);
	}
	std::string name_;
	std::wstring path_;
	std::atomic<bool> stop_ {false};
	std::thread thread_;
};

template <class F> auto Await(F done, int ms = 4000) -> bool {
	for (int waited = 0; waited < ms; waited += 5) {
		if (done()) return true;
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	return done();
}

auto PipeName(const char* role) -> std::string {
	return "pd2r-presentation-flow-check-" + std::string(role) + "-" + std::to_string(GetCurrentProcessId());
}

// A simulated guest process: its companion, its presentation and the records it keeps.
struct Player {
	const char* name;
	uint32_t unit;
	Slot slot;
	HostSession::Peer peer;
	Guest guest;
	Relays relays;
	Companion companion;
	std::atomic<int> replies {0};
	auto Start(const std::string& pipe) -> bool {
		return companion.Start(pipe, [this](const Request& request, std::string_view text, bool ok) {
			guest.Replied(request, text, ok, g_now, g_service.trust);
			++replies;
		});
	}
	// Frame until the guest has a presentation to send (empty: none came).
	auto Next(int ms = 4000) -> std::string {
		char out[MaxText];
		size_t size = 0;
		Await([&] { return (size = guest.Take(name, g_now, companion, out, sizeof(out))) != 0; }, ms);
		return {out, size};
	}
};

struct HostSide {
	HostSession session;
	Companion companion;
	GameOpening opening;
	uint64_t epoch = 0;
	std::atomic<int> replies {0};
	auto Start(const std::string& pipe) -> bool {
		return companion.Start(pipe, [this](const Request& request, std::string_view text, bool ok) {
			std::string_view game;
			int64_t expires = 0;
			if (request.op != Op::GameOpen) return;
			opening.Replied(request.tag, ok && GameReply(text, game, expires) && session.Opened(request.tag, game, expires, g_now), g_now);
			++replies;
		});
	}
	auto Ask() -> bool {  // as the glue: when the game starts, then on every tick
		uint64_t due = 0;
		if (!opening.Due(g_now, due)) return false;
		if (!companion.Ask({Op::GameOpen, due, {}, {}, {}})) opening.Replied(due, false, g_now);
		return true;
	}
	auto Token() -> std::string {
		char game[MaxToken + 1] {};
		uint64_t generation = 0;
		session.Game(game, generation, g_now);
		return game;
	}
	auto Open() -> std::string {
		session.Begin(++epoch);
		opening.Begin(epoch);
		Ask();
		char game[MaxToken + 1] {};
		uint64_t generation = 0;
		Await([&] { return session.Game(game, generation, g_now); });
		return game;
	}
	// The host's handlers for one guest's presentation message, then its relays to every peer.
	auto Deliver(Player& from, std::string_view text, std::string_view actualName, std::initializer_list<Player*> peers,
	             uint64_t tick) -> Result {
		if (!session.Offer(from.peer, text, tick)) return Result::Invalid;
		const Result result = session.Resolve(from.peer, from.slot, from.unit, actualName, g_now, g_service.trust);
		Flush(peers);
		return result;
	}
	void Flush(std::initializer_list<Player*> peers) {
		Relay relays[32];
		const size_t n = session.TakeRelays(relays, std::size(relays));
		for (size_t r = 0; r < n; ++r)
			for (Player* p : peers) {
				Relay copy;  // as the wire does it
				std::memcpy(&copy, &relays[r], sizeof(copy));
				p->relays.Apply(copy, g_service.trust);
			}
	}
};

// What a client draws on that player: the look, by unit and by name.
auto Drawn(Relays& relays, uint32_t unit, std::string_view name, int64_t now, std::string_view look = pd2::appearance::AngelicFootprints) -> bool {
	return relays.Allows(unit, name, look, now) && relays.Allows(name, look, now);
}
auto R(uint32_t unit, uint64_t serial, std::string_view text) -> Relay {  // no text: a withdrawal
	Relay r {unit, serial, static_cast<uint16_t>(text.size()), {}};
	text.copy(r.text, sizeof(r.text));
	return r;
}

void WakePortals() {
	using pd2::persistence::PortalChoice;
	using namespace pd2::portal;
	Service service;
	HostSession host;
	const Slot a {1}, b {2};
	const std::string game = service.Mint("game"), player = service.Mint("join");
	const int64_t start = g_now;
	host.Begin(1);
	check("Wake game open", host.Opened(1, game, start + 3600, start));
	const int request = PortalChoice::Wake;
	check("Wake display is a request", pd2::playtime::AcceptGuestPortal(request, false));
	const auto offer = [&](int seconds, std::string looks) {
		service.looks = looks;
		const auto proof = service.Sign(game, player, "Alpha", start + seconds);
		return host.Offer(11, proof, (seconds + 1) * 1000ULL) &&
		       host.Resolve(11, a, 101, "Alpha", start + seconds, service.trust) == Result::Accepted;
	};
	const auto shown = [&](int seconds, bool expected) {
		const int choice = host.Portal(a, 101, request, start + seconds);
		const int stat = Next(WakeVariant, Variant(choice, VariantCount));
		entrance_look::Looks looks;
		// Map opened between player samples: even a stale Wake stat requires current proof.
		looks.Record(177, entrance_look::OpeningVariant(true, WakeVariant, choice == PortalChoice::Wake));
		return choice == (expected ? request : PortalChoice::Blue) && stat == (expected ? WakeVariant : 0) &&
		       looks.Lookup(entrance_look::Harrogath, 177) == stat;
	};
	constexpr auto wake = R"("archangels_wake")";
	check("no proof leaves both portals stock", shown(0, false));
	check("an unrelated look grants no Wake", offer(1, R"("angelic_footprints")") && shown(1, false));
	check("verified Wake reaches both portals", offer(2, wake) && shown(2, true));
	using pd2::persistence::BackChoice;
	check("Wake grants no Wings", !host.Wings(a, 101, BackChoice::Wings, start + 2));
	check("same unit or same admission alone is insufficient",
	      host.Portal(b, 101, request, start + 2) == PortalChoice::Blue &&
	      host.Portal(a, 102, request, start + 2) == PortalChoice::Blue);
	check("a replacement can withdraw Wake", offer(3, "") && shown(3, false));
	check("renewal restores the same request until expiry", offer(4, wake) && shown(603, true) && shown(604, false));
	// #3540: Wings follows the same verified slot; Wake and the other slot stay as they are.
	check("a fresh proof restores an expired look", offer(605, R"("archangels_wake","angelic_wings")") && shown(605, true));
	check("Wings require the current guest slot and unit together",
	      host.Wings(a, 101, BackChoice::Wings, start + 605) && !host.Wings(b, 101, BackChoice::Wings, start + 605) &&
	      !host.Wings(a, 102, BackChoice::Wings, start + 605));
	check("removing Wings hides them", !host.Wings(a, 101, BackChoice::None, start + 605) && !host.Wings(a, 101, -1, start + 605));
	check("Wings expire with the proof", host.Wings(a, 101, BackChoice::Wings, start + 1204) &&
	      !host.Wings(a, 101, BackChoice::Wings, start + 1205));
	// The game can reuse a unit id before the previous admission is retired.
	service.looks = wake;
	const auto other = service.Sign(game, service.Mint("join"), "Beta", start + 606);
	check("a reused unit now belongs to a different guest",
	      host.Offer(12, other, 607000) && host.Resolve(12, b, 101, "Beta", start + 606, service.trust) == Result::Accepted &&
	      host.Portal(b, 101, request, start + 606) == request);
	check("a reused unit cannot retain the previous guest's Wings",
	      !host.Wings(a, 101, BackChoice::Wings, start + 606) && !host.Wings(b, 101, BackChoice::Wings, start + 606));
	host.Leave(b);
	check("a fresh binding restores both looks before retirement",
	      offer(607, R"("archangels_wake","angelic_wings")") && shown(607, true) &&
	      host.Wings(a, 101, BackChoice::Wings, start + 607));
	host.Leave(a);
	check("retirement withdraws Wake", shown(608, false));
	check("retirement withdraws Wings", !host.Wings(a, 101, BackChoice::Wings, start + 608));
	for (int c : {PortalChoice::Follow, PortalChoice::Blue, PortalChoice::Invader, PortalChoice::Chronicle})
		check("other validated choices pass through", host.Portal(a, 101, c, start + 606) == c);
}

void Flow() {
	FakeCompanion hostPipe(PipeName("host")), aPipe(PipeName("alpha")), bPipe(PipeName("beta")), cPipe(PipeName("gamma"));
	HostSide host;
	Player alpha {"Alpha", 101, {1}, 11}, beta {"Beta", 102, {2}, 12}, gamma {"Gamma", 103, {3}, 13};
	check("companions start", host.Start(hostPipe.Name()) && alpha.Start(aPipe.Name()) && beta.Start(bPipe.Name()) &&
	                          gamma.Start(cPipe.Name()));
	check("a bad pipe name refuses", !Companion().Start("pd2r-presentation-short", {}));

	// before any token: no look shows, gameplay goes on
	check("no game: nothing shows", !host.session.Shows(alpha.slot, FootstepsChoice::Angelic, g_now));
	const std::string game = host.Open();
	check("host gets a game token over the pipe", ValidToken(game));
	alpha.guest.Game(game);
	beta.guest.Game(game);
	alpha.relays.Open(game);
	beta.relays.Open(game);

	// a newly equipped guest look appears on the correct player
	const std::string a1 = alpha.Next();
	check("guest receives its presentation", !a1.empty() && g_service.lastPresent.find("\"player\"") == std::string::npos);
	check("guest A accepted", host.Deliver(alpha, a1, "Alpha", {&alpha, &beta}, 1000) == Result::Accepted);
	check("A's look on A", host.session.Shows(alpha.slot, FootstepsChoice::Angelic, g_now));
	check("not on B", !host.session.Shows(beta.slot, FootstepsChoice::Angelic, g_now));
	check("not an unlisted look", !host.session.Shows(alpha.slot, FootstepsChoice::Genesis, g_now));
	check("B's client sees A's record", Drawn(beta.relays, alpha.unit, "Alpha", g_now));
	check("and only the looks it lists", !Drawn(beta.relays, alpha.unit, "Alpha", g_now, pd2::appearance::AngelicWings));
	check("B's client has nothing for B", !beta.relays.Allows(beta.unit, "Beta", pd2::appearance::AngelicFootprints, g_now));
	check("nor for A's unit under another name", !beta.relays.Allows(alpha.unit, "Beta", pd2::appearance::AngelicFootprints, g_now) &&
	                                             !beta.relays.Allows(alpha.unit, "", pd2::appearance::AngelicFootprints, g_now));
	const auto line = beta.relays.ForChat(alpha.unit, "Alpha", beta.unit, g_now);
	check("A's signed title and badge together on B's client",
	      line.title == "[Genesis Founder] " && line.badgeSprite == "PANEL\\pd2r\\member_2");

	// same-name spoof: B's companion signs for "Alpha", but the game calls B's slot Beta
	beta.name = "Alpha";
	const std::string spoof = beta.Next();
	check("spoof refused", host.Deliver(beta, spoof, "Beta", {&alpha, &beta}, 1000) == Result::Forged);
	check("A's replayed presentation from B refused", host.Deliver(beta, a1, "Alpha", {&alpha, &beta}, 3000) == Result::Reused);
	check("one offer a second per peer", !host.session.Offer(beta.peer, a1, 3500));
	check("spoof shows nothing", !host.session.Shows(beta.slot, FootstepsChoice::Angelic, g_now));
	const auto refused = alpha.relays.ForChat(beta.unit, "Beta", alpha.unit, g_now);
	check("the spoof cannot put A's prefix on B", refused.title.empty() && refused.badgeSprite.empty());

	// a late joiner gets the held records with the token
	gamma.guest.Game(game);
	gamma.relays.Open(game);
	Relay records[16];
	const size_t held = host.session.Records(records, std::size(records), g_now);
	for (size_t r = 0; r < held; ++r) gamma.relays.Apply(records[r], g_service.trust);
	check("late joiner sees A", held == 1 && Drawn(gamma.relays, alpha.unit, "Alpha", g_now));
	gamma.relays.Apply(records[0], g_service.trust);
	check("a duplicate relay changes nothing", Drawn(gamma.relays, alpha.unit, "Alpha", g_now));

	// refresh keeps the join token and moves forward
	g_now += 451;
	const int before = g_service.presents;
	const std::string a2 = alpha.Next();
	check("refresh asks with the join token", g_service.presents == before + 1 && g_service.lastPresent.find("\"player\"") != std::string::npos);
	check("refresh accepted", host.Deliver(alpha, a2, "Alpha", {&alpha, &beta}, 5000) == Result::Accepted);
	check("refreshed record supersedes", Drawn(beta.relays, alpha.unit, "Alpha", g_now + 599));
	beta.relays.Apply(records[0], g_service.trust);  // the first record, arriving late
	records[0].serial += 100;
	beta.relays.Apply(records[0], g_service.trust);  // and again under a newer serial
	check("a stale relay cannot replace a newer one", Drawn(beta.relays, alpha.unit, "Alpha", g_now + 599));

	// a refresh that does not move forward is refused, and the next try waits RetryAfter
	{
		std::lock_guard l(g_service.lock);
		g_service.sameIssued = g_now;
	}
	g_now += 451;
	const std::string flat = alpha.Next(300);
	const int afterFlat = g_service.presents;
	check("a non-advancing refresh is dropped", flat.empty() && alpha.replies > 0);
	check("no tight loop after a refused refresh", alpha.Next(200).empty() && g_service.presents == afterFlat);
	{
		std::lock_guard l(g_service.lock);
		g_service.sameIssued = -1;
		g_service.backdate = 471;  // a near-expiry reply: issued just after the last one, 3/4 of its life already past
	}
	g_now += Guest::RetryAfter;
	const std::string late = alpha.Next();
	const int afterLate = g_service.presents;
	check("a near-expiry refresh is taken", !late.empty() && host.Deliver(alpha, late, "Alpha", {&alpha, &beta}, 7000) == Result::Accepted);
	check("no tight loop after a near-expiry refresh", alpha.Next(200).empty() && g_service.presents == afterLate);
	{
		std::lock_guard l(g_service.lock);
		g_service.backdate = 0;
	}

	// expiry: the look goes without another message, everywhere
	g_now += 140;
	check("expired: off on the host", !host.session.Shows(alpha.slot, FootstepsChoice::Angelic, g_now));
	check("expired: off on peers", !Drawn(beta.relays, alpha.unit, "Alpha", g_now));

	// a late reply from before a rejoin of the same game never brings back the spent token
	g_now += Guest::RetryAfter;
	{
		std::lock_guard l(g_service.lock);
		g_service.delayMs = 600;
	}
	const int replies = alpha.replies;
	char out[MaxText];
	check("refresh in flight", alpha.guest.Take("Alpha", g_now, alpha.companion, out, sizeof(out)) == 0 && Await([&] {
		std::lock_guard l(g_service.lock);
		return g_service.lastPresent.find("\"player\"") != std::string::npos;
	}));
	alpha.guest.Left();
	host.session.Leave(alpha.slot);  // the host retires A's slot
	host.Flush({&alpha, &beta});
	check("withdrawn from peers", !Drawn(beta.relays, alpha.unit, "Alpha", g_now + 1));
	alpha.guest.Game(game);  // the same game again
	Await([&] { return alpha.replies > replies; });
	check("the late reply is dropped", alpha.guest.Take("Alpha", g_now, alpha.companion, out, sizeof(out)) == 0);
	{
		std::lock_guard l(g_service.lock);
		g_service.delayMs = 0;
	}
	const std::string rejoin = alpha.Next();
	check("the rejoin asks for a fresh token", !rejoin.empty() && g_service.lastPresent.find("\"player\"") == std::string::npos);
	alpha.slot = {4};  // a new admission
	check("rejoin accepted on its new slot", host.Deliver(alpha, rejoin, "Alpha", {&alpha, &beta}, 9000) == Result::Accepted);
	const std::string spent = g_service.Sign(game, Service::Field(a1, "player"), "Alpha", g_now);
	check("the old token stays spent", host.Deliver(alpha, spent, "Alpha", {&alpha, &beta}, 11000) == Result::Reused);

	// a reused unit id: the newer slot's record replaces the old one
	gamma.name = "Gamma";
	gamma.unit = alpha.unit;
	const std::string g1 = gamma.Next();
	check("a reused unit id takes the new record", host.Deliver(gamma, g1, "Gamma", {&alpha, &beta}, 13000) == Result::Accepted &&
	                                              host.session.Records(records, std::size(records), g_now) == 1);

	// an oversized reply fails and is retried later, not at once
	{
		std::lock_guard l(g_service.lock);
		g_service.oversize = true;
	}
	beta.guest.Left();
	beta.guest.Game(game);
	beta.name = "Beta";
	check("an oversized reply is refused", beta.Next(400).empty());
	{
		std::lock_guard l(g_service.lock);
		g_service.oversize = false;
	}
	const int afterBig = g_service.presents;
	check("and waits before retrying", beta.Next(200).empty() && g_service.presents == afterBig);
	g_now += Guest::RetryAfter;
	check("then succeeds", host.Deliver(beta, beta.Next(), "Beta", {&alpha, &beta}, 15000) == Result::Accepted);

	// another game's presentation, and a guest without a companion
	Player stray {"Stray", 104, {5}, 14};
	stray.guest.Game(game);
	check("no companion: no presentation, nothing shows", stray.Next(100).empty() && !host.session.Shows(stray.slot, FootstepsChoice::Angelic, g_now));

	// game end: the companion hears it; the next game starts clean
	char token[MaxToken + 1];
	check("game ends with its token", host.session.End(token) && std::string_view(token) == game);
	Request close {Op::GameClose, 0, {}, {}, {}};
	std::memcpy(close.game, token, sizeof(close.game));
	host.companion.Ask(close);
	check("companion told", Await([] {
		std::lock_guard l(g_service.lock);
		return g_service.closes > 0;
	}));
	check("ended: nothing shows", !host.session.Shows(beta.slot, FootstepsChoice::Angelic, g_now));
	const std::string next = host.Open();
	check("a new game token", ValidToken(next) && next != game);
	check("an old presentation does not cross games", host.Deliver(beta, rejoin, "Alpha", {}, 20000) != Result::Accepted);
	check("a stale epoch cannot open", !host.session.Opened(host.epoch - 1, "game-token-zzzzzzzz", g_now + 100, g_now));
}

// #3753: a failed answer to the host's one request left the whole game without a token.
void GameToken() {
	FakeCompanion pipe(PipeName("retry"));
	HostSide host;
	check("the retry host starts", host.Start(pipe.Name()));
	const auto busy = [](bool on) {
		std::lock_guard l(g_service.lock);
		g_service.busy = on;
		return g_service.opens;
	};
	const int64_t now = g_now;
	const int before = busy(true);
	host.session.Begin(++host.epoch);
	host.opening.Begin(host.epoch);
	check("a new game asks at once, and once", host.Ask() && !host.Ask());
	check("a busy service gives no token", Await([&] { return host.replies == 1; }) && host.Token().empty());
	g_now += GameOpening::RetryAfter - 1;
	check("no retry before 30 s", !host.Ask());
	++g_now;
	check("one at 30 s, refused again", host.Ask() && Await([&] { return host.replies == 2; }) && host.Token().empty());
	busy(false);
	g_now += GameOpening::RetryAfter;
	check("the next one opens the game", host.Ask() && Await([&] { return host.replies == 3; }) && ValidToken(host.Token()));
	g_now += GameOpening::RetryAfter;
	check("an open game asks no more", !host.Ask() && busy(true) == before + 3);

	host.session.Begin(++host.epoch);
	host.opening.Begin(host.epoch);
	check("the next game asks", host.Ask() && Await([&] { return host.replies == 4; }));
	host.opening.Replied(host.epoch - 1, true, g_now);  // a late reply of the game before
	g_now += GameOpening::RetryAfter;
	check("a reply of the game before does not end the asking", host.Ask() && Await([&] { return host.replies == 5; }));
	host.opening.End();
	g_now += GameOpening::RetryAfter;
	check("an ended game asks no more", !host.Ask());
	busy(false);
	g_now = now;
}

void Grants() {
	using namespace pd2::appearance;
	using resurrected::DeviceKey, resurrected::DeviceProof, resurrected::GrantResult, resurrected::MaxGrant;
	FakeCompanion pipe(PipeName("account"));
	static bool ours = true;  // the device proof is its own check (account_grant_check): here it answers this
	ours = true;
	const DeviceProof device = [](const DeviceKey&) noexcept -> bool { return ours; };
	AccountRefresh refresh;
	const auto replied = [&](std::string_view text, bool ok, int64_t now) { refresh.Replied(text, ok, now, g_service.trust, device); };
	Companion companion;
	std::atomic<int> replies {0};
	companion.Start(pipe.Name(), [&](const Request& request, std::string_view text, bool ok) {
		if (request.op == Op::Grant) replied(text, ok, g_now);
		++replies;
	});
	const auto ask = [&](const std::string& reply) {  // one round trip over the pipe
		{
			std::lock_guard l(g_service.lock);
			g_service.grant = reply;
		}
		const int before = replies;
		companion.Ask({Op::Grant, 0, {}, {}, {}});
		check("the companion answered", Await([&] { return replies > before; }) && g_service.lastOp == "grant");
	};
	const std::string steps = R"({"id":"angelic_footprints","until":null})", wings = R"({"id":"angelic_wings","until":null})";
	const int64_t now = g_now;
	constexpr int64_t Every = AccountRefresh::Every, Retry = Guest::RetryAfter;

	Unpublish();
	check("nothing to refresh before the launch grant", !refresh.Due(now));
	Account launch;
	check("the launch grant", VerifyGrant(g_service.Grant(5, now, steps), g_service.trust, device, launch) == GrantResult::Verified);
	Publish(launch);
	check("due after ten minutes, once", !refresh.Due(now) && !refresh.Due(now + Every - 1) && refresh.Due(now + Every) &&
	                                         !refresh.Due(now + Every));
	g_now = now + Every;
	ask(g_service.Grant(6, g_now, steps + "," + wings));
	check("a newer grant replaces it", Owns(AngelicFootprints, g_now) && Owns(AngelicWings, g_now));
	check("and the next is ten minutes on", !refresh.Due(g_now + Every - 1) && refresh.Due(g_now + Every));
	ask(g_service.Grant(6, g_now, steps));
	check("the same revision is taken", Owns(AngelicFootprints, g_now) && !Owns(AngelicWings, g_now));

	// failed calls keep the snapshot and ask again in 30 s
	const std::string newer = g_service.Grant(7, g_now, wings);
	const auto bent = [&](const std::string& from, const std::string& to) { return std::string(newer).replace(newer.find(from), from.size(), to); };
	const std::string wide = R"({"version":1,"padding":")" + std::string(MaxGrant, 'x') + "\"}";
	uint64_t kept = Revision;
	const auto failed = [&](const char* label) {
		check(label, Revision == kept && Owns(AngelicFootprints, g_now) && !Owns(AngelicWings, g_now));
		check("a failed call waits 30 s", !refresh.Due(g_now + Retry - 1) && refresh.Due(g_now + Retry));
	};
	ask(g_service.Grant(5, g_now, wings));
	failed("a lower revision");
	for (const std::string& bad : {std::string(R"({"error":"unavailable"})"), std::string(R"({"genesis_footsteps":true})"), std::string("nul"),
	                               std::string(" null"), bent("angelic_wings", "angelic_wingz"), bent("\"revision\":7", "\"revision\":8"), wide}) {
		ask(bad);
		failed(("no grant: " + bad.substr(0, 40)).c_str());
	}
	ours = false;
	ask(newer);
	failed("a grant for another device");
	ours = true;
	replied({}, false, g_now);
	failed("no reply");

	ask("null");
	check("signed out owns nothing", Revision > kept && !Owns(AngelicFootprints, g_now));
	ask(g_service.Grant(1, g_now, wings));
	check("then another account's grant starts over", Owns(AngelicWings, g_now) && !Owns(AngelicFootprints, g_now));

	// a full-size grant is longer than a presentation may be
	std::string many;
	for (int n = 0; n < 15; ++n) many += "{\"id\":\"a_look_unknown_here_padded_x_" + std::string(1, static_cast<char>('a' + n)) + "\",\"until\":1900000000},";
	const std::string large = g_service.Grant(2, g_now, many + steps);
	ask(large);
	check("a grant over 1024 bytes", large.size() > MaxText && large.size() <= MaxGrant && Owns(AngelicFootprints, g_now));

	// timed entries: asked again at the next end, never sooner than 30 s, and each lapses alone
	const auto timed = [&](int revision, int64_t end) {
		return g_service.Grant(revision, g_now, "{\"id\":\"angelic_wings\",\"until\":" + std::to_string(end) + "}," + steps,
		                       "{\"id\":\"member_2\",\"until\":" + std::to_string(end + 100) + "}");
	};
	Account seen;
	const int64_t end = g_now + 90;
	ask(timed(3, end));
	check("a timed look lapses alone", Read(seen) && seen.Owns(AngelicWings, end - 1) && !seen.Owns(AngelicWings, end) && seen.Owns(AngelicFootprints, end) &&
	                                       seen.Shown(seen.badge, end) == "member_2" && seen.Shown(seen.badge, end + 100).empty() &&
	                                       seen.Shown(seen.title, end + 100) == "genesis_founder");
	check("due at the first end", !refresh.Due(end - 1) && refresh.Due(end));
	replied(timed(4, end), true, end);
	check("an ended look sets no loop: the badge's end is next", !refresh.Due(end + 99) && refresh.Due(end + 100));
	replied(timed(5, end + 105), true, end + 100);
	check("an end within 30 s waits the 30 s", !refresh.Due(end + 129) && refresh.Due(end + 130));

	// a choice survives losing the look and shows again with the next grant
	pd2::playtime::CosmeticChoices choices;
	choices.Update(std::nullopt, std::nullopt, std::nullopt, pd2::persistence::BackChoice {pd2::persistence::BackChoice::Wings, true});
	ask(g_service.Grant(6, g_now, steps));
	check("without the look the choice stays and is not worn", !choices.Wings(g_now) && choices.back == pd2::persistence::BackChoice::Wings);
	ask(g_service.Grant(7, g_now, wings));
	check("and is worn again", choices.Wings(g_now));
	Unpublish();
	g_now = now;
}

// Many publications while readers copy: every copy is one whole snapshot, never a mix.
void Snapshots() {
	std::atomic<bool> done {false};
	std::atomic<int> torn {0}, reads {0};
	const auto make = [](int64_t k) {
		pd2::appearance::Account a;
		a.issued = k;
		a.revision = k + 900;
		for (auto& look : a.looks) look.until = k + 1000;
		a.title.until = k + 2000;
		return a;
	};
	pd2::appearance::Publish(make(0));
	std::thread readers[3];
	for (auto& reader : readers)
		reader = std::thread([&] {
			while (!done) {
				pd2::appearance::Account a;
				if (pd2::appearance::Read(a)) {
					bool same = a.revision == a.issued + 900 && a.title.until == a.issued + 2000;
					for (const auto& look : a.looks) same = same && look.until == a.issued + 1000;
					if (!same) ++torn;
					++reads;
				}
				pd2::appearance::Owns(pd2::appearance::AngelicFootprints, 5);
			}
		});
	for (int64_t k = 1; k <= 200000; ++k) pd2::appearance::Publish(make(k));
	done = true;
	for (auto& reader : readers) reader.join();
	check("200000 publications under readers: no torn snapshot", torn == 0 && reads > 0);
	pd2::appearance::Account last;
	check("the last publication is current", pd2::appearance::Read(last) && last.issued == 200000);
	pd2::appearance::Unpublish();
	check("unpublished owns nothing", !pd2::appearance::Read(last) && !pd2::appearance::Owns(pd2::appearance::AngelicFootprints, 5));
}

void Chat() {
	using namespace pd2::appearance;
	const auto plain = [](ChatPrefix p) { return p.title.empty() && p.badgeSprite.empty(); };
	Relays peers;
	constexpr uint32_t local = 7, remote = 8;
	Account account;  // the title from 100 (the issue less the skew) until 125, a permanent badge
	account.issued = 400;
	account.title = {"genesis_founder", 125};
	account.badge = {"member_1", Permanent};
	Publish(account);
	constexpr std::string_view game = "game-token-chat0001", join = "join-token-chat0001";
	peers.Open(game);
	Service service;
	service.lifetime = 140;
	const auto text = [&](int64_t issued, const char* title, const char* badge) {
		return service.Sign(std::string(game), std::string(join), "Remote", issued, title, badge);
	};
	const auto apply = [&](const Relay& r) { peers.Apply(r, service.trust); };
	const auto chat = [&](uint32_t sender, int64_t now) { return peers.ForChat(sender, sender == local ? "Local" : "Remote", local, now); };
	apply(R(remote, 1, text(0, "future_title", "member_3")));
	const auto mine = chat(local, 100);
	check("local line uses both snapshot grants", mine.title == "[Genesis Founder] " && mine.badgeSprite == "PANEL\\pd2r\\member_1");
	const auto later = chat(local, 125);
	check("local title lapses independently", later.title.empty() && later.badgeSprite == mine.badgeSprite);
	check("a timed title waits for its grant; a permanent badge does not", chat(local, 99).title.empty() && chat(local, 99).badgeSprite == mine.badgeSprite);
	const auto theirs = chat(remote, 100);
	check("unknown title stays hidden without borrowing the local one",
	      theirs.title.empty() && theirs.badgeSprite == "PANEL\\pd2r\\member_3");
	check("no prefix without a known player and local session",
	      plain(chat(0, 100)) && plain(chat(UINT32_MAX, 100)) && plain(chat(9, 100)) && plain(peers.ForChat(remote, "Remote", UINT32_MAX, 100)));
	check("a line under another name has no prefix", plain(peers.ForChat(remote, "Local", local, 100)) && plain(peers.ForChat(remote, "", local, 100)));
	check("expired relay has no prefix", plain(chat(remote, 140)));
	const Relay record = R(remote, 2, text(1, "genesis_founder", "member_30"));
	apply(record);
	const auto replaced = chat(remote, 110);
	check("unknown badge never becomes a path", replaced.title == mine.title && replaced.badgeSprite.empty());
	apply(R(remote, 3, {}));
	apply(record);
	check("withdrawal suppresses even a delayed record", plain(chat(remote, 110)));
	Unpublish();
	apply(R(local, 4, service.Sign(std::string(game), "join-token-chat0002", "Local", 2)));
	check("an absent snapshot never falls back to a relay for this unit", plain(chat(local, 110)) &&
	      peers.Allows(local, "Local", AngelicFootprints, 110));
}

void ChatRows() {
	using namespace pd2::chat;
	// The name and a name-looking message do not supply the ID. The wire form is shorter than
	// the expanded structure even for a normal player message.
	uint8_t packet[] {0x26, 1, 0, 0, 8, 1, 0, 0, 0, 4, 'A', 0, 'B', ':', ' ', 'x', 0};
	std::string_view shown;
	check("packed player line uses the header", Sender(packet) == 264 && Sender(packet, &shown) == 264 && shown == "A");
	for (size_t n = 0; n < sizeof(packet); ++n) check("truncated chat", !Sender({packet, n}));
	for (uint8_t type : std::array<uint8_t, 3> {4, 5, 0xd2}) {
		packet[1] = type;
		check("system, overhead or console", !Sender(packet));
	}
	packet[1] = 1;
	packet[3] = 1;
	check("non-player", !Sender(packet));
	packet[3] = 0;
	packet[10] = 0;
	check("missing sender", !Sender(packet));
	packet[10] = 'A';
	packet[12] = 0;
	check("empty or embedded terminator", !Sender(packet));
	packet[12] = 'B';
	packet[4] = packet[5] = 0;
	check("zero id", !Sender(packet));

	Rows rows;
	rows.Reset(7);
	Scope scope;
	int slots[70] {}, source {}, unrelated {};
	const Line line {rows.Session(), {"[Genesis Founder] ", "PANEL\\pd2r\\member_2"}};
	const auto empty = [](Line l) { return !Select(l.prefix).Inset(); };
	scope.Dispatch(line, [&] {
		scope.Push(true, &source, [&] {
			check("different native source", empty(scope.Copy(&unrelated)));
			rows.Assign(&slots[0], scope.Copy(&source));
			scope.Push(false, &source, [&] {
				check("nested local push stays plain", empty(scope.Copy(&source)));
				return 0;
			});
			scope.Dispatch({}, [&] { check("nested command masks the push", empty(scope.Copy(&source))); });
			rows.Assign(&slots[1], scope.Copy(&source));
			return 0;
		});
		scope.Push(true, &source, [&] {
			check("second push cannot reuse sender", empty(scope.Copy(&source)));
			return 0;
		});
	});
	check("no pending sender", empty(scope.Copy(&source)) && empty(scope.command));
	scope.Dispatch(line, [&] {
		scope.Push(false, &source, [&] {
			check("wrong caller stays plain", empty(scope.Copy(&source)));
			return 0;
		});
		check("unrelated first push discarded the candidate", empty(scope.command));
	});
	const auto both = Select(rows.Lookup(&slots[1]).prefix);
	check("both HUD copies", both.title && both.badge == 2 && Select(rows.Lookup(&slots[0]).prefix).badge == 2);
	check("one line with room", both.Fits(726, 1.f, 50) && !both.Fits(727, 1.f, 50));
	check("HD text pixels on a full width row", both.Fits(243, .5f, 80) && both.Fits(363, .5f, 80) &&
	      !both.Fits(364, .5f, 80) && !both.Fits(550, .5f, 80));
	check("wrapped or invalid geometry stays plain", !both.Fits(242, .5f, 160) && !both.Fits(242, .5f, 49) &&
	      !both.Fits(0, .5f, 80) && !both.Fits(242, 0.f, 80));
	check("unknown controls stay hidden", !Select({"unknown", "PANEL\\pd2r\\member_20"}).Inset());
	rows.Assign(&slots[0], {});
	check("recycled slot cleared", empty(rows.Lookup(&slots[0])) && !empty(rows.Lookup(&slots[1])));
	rows.Reset(UINT32_MAX);
	rows.Reset(7);
	rows.Assign(&slots[2], line);
	check("same id in another game and a late constructor", empty(rows.Lookup(&slots[1])) && empty(rows.Lookup(&slots[2])));
	for (int& slot : slots) rows.Assign(&slot, {rows.Session(), line.prefix});
	check("bounded eviction stays plain", empty(rows.Lookup(&slots[0])) && !empty(rows.Lookup(&slots[69])));
}

// Relays out of order, through the production table.
void RelayOrder() {
	Relays relays;
	const std::string game = "game-token-order001";
	const int64_t now = g_now;
	relays.Open(game);
	const auto apply = [&](const Relay& r) { relays.Apply(r, g_service.trust); };
	// one player per unit, its token from its join
	const auto record = [&](uint32_t unit, uint64_t serial, int64_t issued, int join = 0) {
		return R(unit, serial, g_service.Sign(game, "join-token-" + std::to_string(100000 + unit * 10 + join), "U" + std::to_string(unit * 10 + join), issued));
	};
	const auto shown = [&](uint32_t unit, int64_t at, int join = 0) {
		return relays.Allows(unit, "U" + std::to_string(unit * 10 + join), pd2::appearance::AngelicFootprints, at);
	};
	apply(R(7, 2, {}));                // a withdrawal for a unit never seen
	apply(record(7, 1, now));          // its older record, delayed
	check("an unseen withdrawal still blocks the older record", !shown(7, now));
	apply(record(7, 3, now));
	check("a newer record shows", shown(7, now));
	apply(R(7, 4, {}));
	apply(record(7, 3, now));
	check("a withdrawn record cannot return by repeat", !shown(7, now));
	apply(record(7, 5, now));
	check("nor by the same text under a newer serial", !shown(7, now));
	apply(record(8, 10, now));
	apply(record(8, 12, now, 1));  // the unit id reused by a newer slot
	apply(record(8, 10, now));
	check("a reused unit keeps the newer slot's record", shown(8, now, 1) && !shown(8, now));
	// the table is bounded: evictions raise a floor, so an evicted unit's older record still cannot return
	for (uint32_t u = 100; u < 100 + MaxSlots; ++u) apply(record(u, 20 + u, now));
	apply(record(7, 1, now + 1));
	apply(record(8, 11, now + 1, 1));
	check("evicted units' older records stay out", !shown(7, now + 1) && !shown(8, now + 1, 1));
	check("newer units still show", shown(100 + MaxSlots - 1, now));
	apply(record(500, 1000, now));
	check("a new unit after evictions shows", shown(500, now));
	apply(record(100, 1001, now + 1));
	check("an evicted unit's refresh shows again", shown(100, now + 1));
	relays.Open(game);  // the host repeats its token
	check("the same token changes nothing", shown(500, now));
	relays.Open("game-token-order002");  // a new game
	check("a new game drops every record", !shown(500, now));
	apply(R(7, 1, g_service.Sign("game-token-order002", "join-token-next0001", "Next", now)));
	check("and starts its serials again", relays.Allows(7, "Next", pd2::appearance::AngelicFootprints, now) &&
	                                      !relays.Allows(7, "Next", pd2::appearance::AngelicFootprints, now + 600));
	relays.Clear();
	apply(R(7, 2, g_service.Sign("game-token-order002", "join-token-next0001", "Next", now + 1)));
	check("outside a game nothing is taken", !relays.Allows(7, "Next", pd2::appearance::AngelicFootprints, now + 1));
}

// A host that sends whatever it likes: only the service's own text for this game and this player's name draws a look.
void ForgedRelays() {
	using namespace pd2::appearance;
	const std::string game = "game-token-forge001", join = "join-token-forge001";
	const int64_t now = g_now;
	Service service;
	service.looks = R"("angelic_wings")";
	const std::string good = service.Sign(game, join, "Alpha", now);
	const auto drawn = [&](const std::string& text, std::string_view name = "Alpha", int64_t at = 0) {
		Relays relays;
		relays.Open(game);
		relays.Apply(R(5, 1, text), service.trust);
		return Drawn(relays, 5, name, at ? at : now, AngelicWings);
	};
	check("the service's text draws its look", drawn(good) && drawn(good, "ALPHA"));
	check("no other name", !drawn(good, "Beta") && !drawn(good, "Alph") && !drawn(good, ""));
	auto text = good;
	text.replace(text.find("angelic_wings"), 13, "archangels_wake");
	check("a look the host adds breaks the proof", !drawn(text) && !drawn("{}") && !drawn("angelic_wings"));
	text = good;
	text.replace(text.find("Alpha"), 5, "Gamma");
	check("so does another name", !drawn(text, "Gamma"));
	check("another game's text", !drawn(service.Sign("game-token-forge002", join, "Alpha", now)));
	Service stranger;
	stranger.secret[0] ^= 1;  // not the pinned key
	stranger.looks = service.looks;
	check("another signer", !drawn(stranger.Sign(game, join, "Alpha", now)));
	service.lifetime = MaxLifetime + 1;
	check("a longer life than the service gives", !drawn(service.Sign(game, join, "Alpha", now)));
	service.lifetime = MaxLifetime;
	check("expired on this clock", !drawn(good, "Alpha", now + 600) && drawn(good, "Alpha", now + 599));
	check("issued ahead of this clock: kept, and shown once it holds",
	      !drawn(service.Sign(game, join, "Alpha", now + 90)) && drawn(service.Sign(game, join, "Alpha", now + 90), "Alpha", now + 90));

	// one token, one unit: the player's own text beside another player of the same name
	Relays relays;
	relays.Open(game);
	relays.Apply(R(5, 1, good), service.trust);
	relays.Apply(R(6, 2, good), service.trust);
	relays.Apply(R(6, 3, service.Sign(game, join, "Alpha", now + 1)), service.trust);
	check("another unit cannot carry the token", Drawn(relays, 5, "Alpha", now, AngelicWings) && !relays.Allows(6, "Alpha", AngelicWings, now + 1));
	relays.Apply(R(5, 4, {}), service.trust);
	relays.Apply(R(6, 5, good), service.trust);
	check("nor after its owner left", !relays.Allows("Alpha", AngelicWings, now));
	// a refused text leaves what is held
	relays.Apply(R(7, 6, service.Sign(game, "join-token-forge007", "Gamma", now)), service.trust);
	relays.Apply(R(7, 7, "garbage"), service.trust);
	Relay wild = R(7, 8, {});
	wild.size = MaxText + 1;
	relays.Apply(wild, service.trust);
	check("a refused message leaves the held record", Drawn(relays, 7, "Gamma", now, AngelicWings));
	// a refresh can take a look away
	service.looks = "";
	relays.Apply(R(7, 9, service.Sign(game, "join-token-forge007", "Gamma", now + 1)), service.trust);
	check("a refresh without the look takes it off", !relays.Allows(7, "Gamma", AngelicWings, now + 1));
}

// The host's own player goes the way a guest's does: its text, its record, every peer's own check.
void HostRecord() {
	const std::string game = "game-token-host0001", join = "join-token-host0001";
	const int64_t now = g_now;
	HostSession host;
	host.Begin(1);
	const auto text = g_service.Sign(game, join, "Host", now);
	check("no token yet: no record", host.Own(1, "Host", text, now, g_service.trust) == Result::NoGame);
	check("host game", host.Opened(1, game, now + 3600, now));
	check("its own name only", host.Own(1, "Other", text, now, g_service.trust) == Result::Forged && host.Own(0, "Host", text, now, g_service.trust) == Result::Invalid);
	check("the host's record is taken", host.Own(1, "Host", text, now, g_service.trust) == Result::Accepted);
	Relay out[4];
	Relays peer;
	peer.Open(game);
	check("and relayed whole", host.TakeRelays(out, 4) == 1 && out[0].unitId == 1 && out[0].Text() == text);
	peer.Apply(out[0], g_service.trust);
	check("a peer draws the host's look", Drawn(peer, 1, "Host", now));
	check("a joining peer gets it", host.Records(out, 4, now) == 1 && host.Records(out, 4, now + 600) == 0);
	check("a guest cannot offer the host's text", host.Offer(9, text, 5000) &&
	      host.Resolve(9, {7}, 2, "Host", now, g_service.trust) == Result::Reused);
	check("it refreshes", host.Own(1, "Host", g_service.Sign(game, join, "Host", now + 450), now + 450, g_service.trust) == Result::Accepted &&
	                      host.TakeRelays(out, 4) == 1);
	peer.Apply(out[0], g_service.trust);
	check("and stays drawn", Drawn(peer, 1, "Host", now + 700));
}

}  // namespace

int main() {
	WakePortals();
	Flow();
	GameToken();
	Grants();
	Snapshots();
	Chat();
	ChatRows();
	RelayOrder();
	ForgedRelays();
	HostRecord();
	if (failures) return 1;
	std::printf("presentation_flow_check: ok\n");
	return 0;
}
