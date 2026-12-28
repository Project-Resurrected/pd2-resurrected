// Verified presentation (#3540): this process's companion, guest, host session, relays and account refresh.
#define NOMINMAX
#include <windows.h>

#include "presentation_glue.h"
#include "../character_time.h"
#include "../lan_identity.h"
#include "log.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <ctime>

namespace pd2::presentation::link {
namespace {

Companion g_companion;
Guest g_guest;
HostSession g_session;
GameOpening g_opening;
Relays g_relays;
AccountRefresh g_account;
std::atomic<bool> g_hosting {false};  // this process hosts the game: its own client takes the token from its session

// The worker thread: replies and the account schedule.
void Replied(const Request& request, std::string_view text, bool ok) noexcept {
	const int64_t now = std::time(nullptr);
	switch (request.op) {
	case Op::GameOpen: {
		std::string_view game;
		int64_t expires = 0;
		g_opening.Replied(request.tag, ok && GameReply(text, game, expires) && lan::OpenPresentation(request.tag, game, expires), now);
		break;
	}
	case Op::Present: g_guest.Replied(request, text, ok, now, Pinned); break;
	case Op::Grant: g_account.Replied(text, ok, now, Pinned, resurrected::ProveDevice); break;
	case Op::GameClose: break;
	}
}

void AskGame(int64_t now) noexcept {
	uint64_t epoch = 0;
	if (g_opening.Due(now, epoch) && !g_companion.Ask({Op::GameOpen, epoch, {}, {}, {}})) g_opening.Replied(epoch, false, now);
}

void Tick(Companion& companion) noexcept {
	const int64_t now = std::time(nullptr);
	AskGame(now);
	if (g_account.Due(now) && !companion.Ask({Op::Grant, 0, {}, {}, {}})) g_account.Replied({}, false, now, Pinned, resurrected::ProveDevice);
}

}  // namespace

void Start() noexcept {
#ifdef PD2R_PRESENTATION_TEST_TRUST
	plog::Warn("presentation: %s build, test keys only: not for release", TestTrustMark);
#endif
	char name[96] {};
	const DWORD n = GetEnvironmentVariableA("PD2R_PRESENTATION_PIPE", name, sizeof(name));
	if (n == 0 || n >= sizeof(name)) return;  // no companion this launch: guests' account looks stay off
	if (!g_companion.Start({name, n}, Replied, Tick)) plog::Warn("presentation: invalid companion pipe name; account looks stay off");
}

void Stop() noexcept { g_companion.Stop(); }

auto Session() noexcept -> HostSession& { return g_session; }

void OpenGame(uint64_t epoch) noexcept {
	g_hosting = true;
	g_guest.Left();
	g_relays.Clear();
	g_opening.Begin(epoch);
	AskGame(std::time(nullptr));  // no answer: Tick asks again; no companion: no token, looks stay off
}

void CloseGame(const char* token) noexcept {
	g_hosting = false;
	g_opening.End();
	g_guest.Left();
	g_relays.Clear();
	Request request {Op::GameClose, 0, {}, {}, {}};
	const size_t n = strnlen(token, MaxToken + 1);
	if (!ValidToken({token, n})) return;
	std::memcpy(request.game, token, n);
	g_companion.Ask(request);
}

auto Hosting() noexcept -> bool { return g_hosting; }

void HostGame(std::string_view game) noexcept {
	g_relays.Open(game);
	if (g_companion.Running()) g_guest.Game(game);
}

void GuestGame(std::string_view game) noexcept {
	if (!g_hosting) HostGame(game);
}

void GuestLeft() noexcept {
	if (g_hosting) return;  // a late event of the game before; CloseGame clears the host's own
	g_guest.Left();
	g_relays.Clear();
}

auto TakePresentation(char* out, size_t cap) noexcept -> size_t {
	char name[MaxName + 1] {};
	if (g_hosting) {
		lan::HostName(name);
	} else {
		const auto replica = playtime::ReadReplicaCharacter();
		std::memcpy(name, replica.name, std::min(sizeof(name) - 1, sizeof(replica.name)));
	}
	return g_guest.Take(name, std::time(nullptr), g_companion, out, cap);
}

void Relayed(const Relay& relay) noexcept { g_relays.Apply(relay, Pinned); }
auto PeerAllows(uint32_t unitId, std::string_view name, std::string_view look, int64_t now) noexcept -> bool {
	return g_relays.Allows(unitId, name, look, now);
}
auto PeerAllows(std::string_view name, std::string_view look, int64_t now) noexcept -> bool { return g_relays.Allows(name, look, now); }
auto ForChat(uint32_t sender, std::string_view name, uint32_t local, int64_t now) noexcept -> ChatPrefix {
	return g_relays.ForChat(sender, name, local, now);
}

}  // namespace pd2::presentation::link
