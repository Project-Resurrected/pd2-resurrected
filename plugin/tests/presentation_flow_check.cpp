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
	bool oversize = false;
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
	auto Sign(const std::string& game, const std::string& player, const std::string& name, int64_t issued) -> std::string {
		const std::string body = "{\"badge\":\"member_2\",\"binding\":{\"game\":\"" + game + "\",\"player\":\"" + player +
		                         "\"},\"character\":\"" + name + "\",\"expires_at\":" + std::to_string(issued + lifetime) +
		                         ",\"issued_at\":" + std::to_string(issued) + ",\"looks\":[" + looks +
		                         "],\"title\":\"genesis_founder\",\"version\":1}";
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
				reply = "{\"game\":\"" + Mint("game") + "\",\"expires_at\":" + std::to_string(g_now + 3600) + ",\"extra\":[1]}";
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
	uint64_t epoch = 0;
	auto Start(const std::string& pipe) -> bool {
		return companion.Start(pipe, [this](const Request& request, std::string_view text, bool ok) {
			std::string_view game;
			int64_t expires = 0;
			if (request.op == Op::GameOpen && ok && GameReply(text, game, expires)) session.Opened(request.tag, game, expires, g_now);
		});
	}
	auto Open() -> std::string {
		session.Begin(++epoch);
		companion.Ask({Op::GameOpen, epoch, {}, {}, {}});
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
				p->relays.Apply(copy);
			}
	}
};

constexpr uint32_t AngelicBit = 1u << 1;  // appearance::Looks[1]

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

	// a newly equipped guest look appears on the correct player
	const std::string a1 = alpha.Next();
	check("guest receives its presentation", !a1.empty() && g_service.lastPresent.find("\"player\"") == std::string::npos);
	check("guest A accepted", host.Deliver(alpha, a1, "Alpha", {&alpha, &beta}, 1000) == Result::Accepted);
	check("A's look on A", host.session.Shows(alpha.slot, FootstepsChoice::Angelic, g_now));
	check("not on B", !host.session.Shows(beta.slot, FootstepsChoice::Angelic, g_now));
	check("not an unlisted look", !host.session.Shows(alpha.slot, FootstepsChoice::Genesis, g_now));
	Relay seen {};
	check("B's client sees A's record", beta.relays.Find(alpha.unit, g_now, seen) && (seen.looks & AngelicBit) &&
	                                    std::string_view(seen.title) == "genesis_founder");
	check("B's client has nothing for B", !beta.relays.Find(beta.unit, g_now, seen));
	const auto line = beta.relays.ForChat(alpha.unit, beta.unit, g_now);
	check("A's signed title and badge together on B's client",
	      line.title == "[Genesis Founder] " && line.badgeSprite == "PANEL\\pd2r\\member_2");

	// same-name spoof: B's companion signs for "Alpha", but the game calls B's slot Beta
	beta.name = "Alpha";
	const std::string spoof = beta.Next();
	check("spoof refused", host.Deliver(beta, spoof, "Beta", {&alpha, &beta}, 1000) == Result::Forged);
	check("A's replayed presentation from B refused", host.Deliver(beta, a1, "Alpha", {&alpha, &beta}, 3000) == Result::Reused);
	check("one offer a second per peer", !host.session.Offer(beta.peer, a1, 3500));
	check("spoof shows nothing", !host.session.Shows(beta.slot, FootstepsChoice::Angelic, g_now));
	const auto refused = alpha.relays.ForChat(beta.unit, alpha.unit, g_now);
	check("the spoof cannot put A's prefix on B", refused.title.empty() && refused.badgeSprite.empty());

	// a late joiner gets the held records with the token
	gamma.guest.Game(game);
	Relay records[16];
	const size_t held = host.session.Records(records, std::size(records), g_now);
	for (size_t r = 0; r < held; ++r) gamma.relays.Apply(records[r]);
	check("late joiner sees A", held == 1 && gamma.relays.Find(alpha.unit, g_now, seen));
	gamma.relays.Apply(records[0]);
	check("a duplicate relay changes nothing", gamma.relays.Find(alpha.unit, g_now, seen) && seen.serial == records[0].serial);

	// refresh keeps the join token and moves forward
	g_now += 451;
	const int before = g_service.presents;
	const std::string a2 = alpha.Next();
	check("refresh asks with the join token", g_service.presents == before + 1 && g_service.lastPresent.find("\"player\"") != std::string::npos);
	check("refresh accepted", host.Deliver(alpha, a2, "Alpha", {&alpha, &beta}, 5000) == Result::Accepted);
	check("refreshed record supersedes", beta.relays.Find(alpha.unit, g_now, seen) && seen.expires == g_now + 600);
	beta.relays.Apply(records[0]);  // the first record, arriving late
	check("a stale relay cannot replace a newer one", beta.relays.Find(alpha.unit, g_now, seen) && seen.expires == g_now + 600);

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
	check("expired: off on peers", !beta.relays.Find(alpha.unit, g_now, seen));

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
	check("withdrawn from peers", !beta.relays.Find(alpha.unit, g_now + 1, seen));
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

auto R(uint32_t unit, uint64_t serial, int64_t expires) -> Relay {
	Relay r {};
	r.unitId = unit;
	r.serial = serial;
	r.expires = expires;
	return r;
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
	Relay record {remote, 1, 140, 0, "future_title", "member_3"};
	peers.Apply(record);
	const auto mine = peers.ForChat(local, local, 100);
	check("local line uses both snapshot grants", mine.title == "[Genesis Founder] " && mine.badgeSprite == "PANEL\\pd2r\\member_1");
	const auto later = peers.ForChat(local, local, 125);
	check("local title lapses independently", later.title.empty() && later.badgeSprite == mine.badgeSprite);
	check("a timed title waits for its grant; a permanent badge does not", peers.ForChat(local, local, 99).title.empty() && peers.ForChat(local, local, 99).badgeSprite == mine.badgeSprite);
	const auto theirs = peers.ForChat(remote, local, 100);
	check("unknown title stays hidden without borrowing the local one",
	      theirs.title.empty() && theirs.badgeSprite == "PANEL\\pd2r\\member_3");
	check("no prefix without a known player and local session",
	      plain(peers.ForChat(0, local, 100)) && plain(peers.ForChat(UINT32_MAX, local, 100)) &&
	      plain(peers.ForChat(9, local, 100)) && plain(peers.ForChat(remote, UINT32_MAX, 100)));
	check("expired relay has no prefix", plain(peers.ForChat(remote, local, 140)));
	record = {remote, 2, 140, 0, "genesis_founder", "member_30"};
	peers.Apply(record);
	const auto replaced = peers.ForChat(remote, local, 110);
	check("unknown badge never becomes a path", replaced.title == mine.title && replaced.badgeSprite.empty());
	peers.Apply(R(remote, 3, 0));
	peers.Apply(record);
	check("withdrawal suppresses even a delayed record", plain(peers.ForChat(remote, local, 110)));
	Unpublish();
	record.unitId = local;
	peers.Apply(record);
	check("an absent snapshot never falls back to a relay for this unit", plain(peers.ForChat(local, local, 110)));
}

void ChatRows() {
	using namespace pd2::chat;
	// The name and a name-looking message do not supply the ID. The wire form is shorter than
	// the expanded structure even for a normal player message.
	uint8_t packet[] {0x26, 1, 0, 0, 8, 1, 0, 0, 0, 4, 'A', 0, 'B', ':', ' ', 'x', 0};
	check("packed player line uses the header", Sender(packet) == 264);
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
	Relay seen;
	const int64_t later = g_now + 600;
	relays.Apply(R(7, 2, 0));      // a withdrawal for a unit never seen
	relays.Apply(R(7, 1, later));  // its older record, delayed
	check("an unseen withdrawal still blocks the older record", !relays.Find(7, g_now, seen));
	relays.Apply(R(7, 3, later));
	check("a newer record shows", relays.Find(7, g_now, seen) && seen.serial == 3);
	relays.Apply(R(7, 4, 0));
	relays.Apply(R(7, 3, later));
	check("a withdrawn record cannot return by repeat", !relays.Find(7, g_now, seen));
	relays.Apply(R(8, 10, later));
	relays.Apply(R(8, 12, later + 1));  // the unit id reused by a newer slot
	relays.Apply(R(8, 10, later));
	check("a reused unit keeps the newer slot's record", relays.Find(8, g_now, seen) && seen.serial == 12);
	// the table is bounded: evictions raise a floor, so an evicted unit's older record still cannot return
	for (uint32_t u = 100; u < 100 + MaxSlots; ++u) relays.Apply(R(u, 20 + u, later));
	relays.Apply(R(7, 1, later));
	relays.Apply(R(8, 11, later));
	check("evicted units' older records stay out", !relays.Find(7, g_now, seen) && !relays.Find(8, g_now, seen));
	check("newer units still show", relays.Find(100 + MaxSlots - 1, g_now, seen));
	relays.Apply(R(500, 1000, later));
	check("a new unit after evictions shows", relays.Find(500, g_now, seen));
	relays.Clear();  // a new game
	relays.Apply(R(7, 1, later));
	check("a new game starts its serials again", relays.Find(7, g_now, seen) && seen.serial == 1);
	check("expired records do not show", !relays.Find(7, later, seen));
}

}  // namespace

int main() {
	WakePortals();
	Flow();
	Grants();
	Snapshots();
	Chat();
	ChatRows();
	RelayOrder();
	if (failures) return 1;
	std::printf("presentation_flow_check: ok\n");
	return 0;
}
