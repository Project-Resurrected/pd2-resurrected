// Verified presentation (#3540): the companion pipe, guest, host session, relays and account refresh.
#define NOMINMAX
#include <windows.h>

#include "presentation_link.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <limits>

namespace pd2::presentation {
namespace {

constexpr DWORD Timeout = 2000;  // per read or write: a stuck companion delays only the worker
constexpr std::string_view PipePrefix = "pd2r-presentation-";

template <size_t N> void Copy(char (&out)[N], std::string_view s) noexcept {
	out[s.copy(out, N - 1)] = '\0';
}

auto IdOk(const char (&s)[appearance::MaxIdSize + 1]) noexcept -> bool {
	const size_t n = strnlen(s, sizeof(s));
	return n < sizeof(s) && (n == 0 || appearance::ValidId({s, n}));
}

}  // namespace

auto GameReply(std::string_view text, std::string_view& game, int64_t& expires) noexcept -> bool {
	static constexpr std::string_view Keys[] = {"game", "expires_at"};
	appearance::detail::Seen<2> seen {Keys};
	appearance::detail::Json j {text};
	return j.Members([&](std::string_view key, bool escaped) {
		bool e = false;
		switch (seen.Find(key, escaped)) {
		case 0: return j.String(game, e) && !e && ValidToken(game);
		case 1: return j.Unsigned(expires);
		case -1: return j.Value();
		default: return false;
		}
	}) && j.End() && seen.All();
}

// ---- Companion ----

auto Companion::Start(std::string_view pipeName, Reply reply, Tick tick) noexcept -> bool {
	if (worker_ || !pipeName.starts_with(PipePrefix) || !ValidToken(pipeName.substr(PipePrefix.size()))) return false;
	const int n = std::swprintf(path_, std::size(path_), L"\\\\.\\pipe\\%.*hs", static_cast<int>(pipeName.size()), pipeName.data());
	if (n <= 0) return false;
	reply_ = std::move(reply);
	tick_ = std::move(tick);
	stop_ = false;
	try {
		worker_ = new std::thread([this] { Work(); });
	} catch (...) {
		return false;
	}
	return true;
}

void Companion::Stop() noexcept {
	{
		std::lock_guard lock(lock_);
		stop_ = true;
	}
	wake_.notify_all();
	if (worker_) {
		worker_->join();
		delete worker_;
		worker_ = nullptr;
	}
	count_ = 0;
}

auto Companion::Ask(const Request& request) noexcept -> bool {
	std::lock_guard lock(lock_);
	if (!worker_ || stop_ || count_ == std::size(jobs_)) return false;
	jobs_[count_++] = request;
	wake_.notify_one();
	return true;
}

// One request, one reply, then close. Identification-level impersonation only: the companion learns who calls.
auto Companion::Call(const char* request, unsigned long size, char* reply, unsigned long cap) noexcept -> unsigned long {
	HANDLE pipe = INVALID_HANDLE_VALUE;
	for (int attempt = 0; attempt < 2 && pipe == INVALID_HANDLE_VALUE; ++attempt) {
		pipe = CreateFileW(path_, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
		                   FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
		if (pipe == INVALID_HANDLE_VALUE && (GetLastError() != ERROR_PIPE_BUSY || !WaitNamedPipeW(path_, 500))) return 0;
	}
	if (pipe == INVALID_HANDLE_VALUE) return 0;
	DWORD got = 0, sent = 0;
	OVERLAPPED io {};
	io.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	DWORD mode = PIPE_READMODE_MESSAGE;
	const auto finish = [&](BOOL started, DWORD& n) {
		if (!started && GetLastError() != ERROR_IO_PENDING) return false;
		if (WaitForSingleObject(io.hEvent, Timeout) != WAIT_OBJECT_0) {
			CancelIoEx(pipe, &io);
			GetOverlappedResult(pipe, &io, &n, TRUE);
			return false;
		}
		return GetOverlappedResult(pipe, &io, &n, FALSE) != FALSE;  // ERROR_MORE_DATA (an oversized reply) fails here
	};
	if (io.hEvent && SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr) &&
	    finish(WriteFile(pipe, request, size, nullptr, &io), sent) && sent == size) {
		ResetEvent(io.hEvent);
		if (!finish(ReadFile(pipe, reply, cap, nullptr, &io), got)) got = 0;
	}
	if (io.hEvent) CloseHandle(io.hEvent);
	CloseHandle(pipe);
	return got;
}

void Companion::Work() noexcept {
	for (;;) {
		Request job {};
		bool have = false;
		{
			std::unique_lock lock(lock_);
			wake_.wait_for(lock, std::chrono::seconds(5), [this] { return stop_ || count_; });
			if (stop_) return;
			if (count_) {
				job = jobs_[0];
				std::copy(jobs_ + 1, jobs_ + count_, jobs_);
				--count_;
				have = true;
			}
		}
		if (tick_) tick_(*this);
		if (!have) continue;
		char request[256];
		int n = -1;
		switch (job.op) {
		case Op::GameOpen: n = std::snprintf(request, sizeof(request), R"({"op":"game_open","version":1})"); break;
		case Op::GameClose: n = std::snprintf(request, sizeof(request), R"({"op":"game_close","version":1,"game":"%s"})", job.game); break;
		case Op::Account: n = std::snprintf(request, sizeof(request), R"({"op":"account","version":1})"); break;
		case Op::Present:
			n = job.player[0] ? std::snprintf(request, sizeof(request),
			                                  R"({"op":"presentation","version":1,"game":"%s","character":"%s","player":"%s"})",
			                                  job.game, job.character, job.player)
			                  : std::snprintf(request, sizeof(request), R"({"op":"presentation","version":1,"game":"%s","character":"%s"})",
			                                  job.game, job.character);
			break;
		}
		char reply[MaxText];
		const DWORD got = n > 0 && n < static_cast<int>(sizeof(request)) ? Call(request, static_cast<DWORD>(n), reply, sizeof(reply)) : 0;
		if (reply_) reply_(job, {reply, got}, got > 0);
	}
}

// ---- Guest ----

void Guest::Game(std::string_view game) noexcept {
	std::lock_guard lock(lock_);
	if (!ValidToken(game) || std::string_view(s_.game) == game) return;
	++join_;
	s_ = {};
	Copy(s_.game, game);
}

void Guest::Left() noexcept {
	std::lock_guard lock(lock_);
	++join_;
	s_ = {};
}

auto Guest::Join() noexcept -> uint64_t {
	std::lock_guard lock(lock_);
	return join_;
}

auto Guest::Take(std::string_view character, int64_t now, Companion& companion, char* out, size_t cap) noexcept -> size_t {
	std::lock_guard lock(lock_);
	if (!s_.game[0]) return 0;
	if (s_.character[0] && character != s_.character) {  // another character: its token never carries over
		++join_;
		char game[MaxToken + 1];
		Copy(game, s_.game);
		s_ = {};
		Copy(s_.game, game);
	}
	if (s_.size) {
		const size_t size = s_.size <= cap ? s_.size : 0;
		std::memcpy(out, s_.out, size);
		s_.size = 0;
		return size;
	}
	if (s_.inflight || now < (s_.player[0] ? s_.refreshAt : s_.retryAt) || !detail::Plain(character, MaxName)) return 0;
	Request request {Op::Present, join_, {}, {}, {}};
	Copy(request.game, s_.game);
	Copy(request.character, character);
	Copy(request.player, s_.player);
	Copy(s_.character, character);
	if (companion.Ask(request)) s_.inflight = true;
	else s_.retryAt = s_.refreshAt = now + RetryAfter;
	return 0;
}

void Guest::Replied(const Request& request, std::string_view text, bool ok, int64_t now, const Trust& trust) noexcept {
	if (request.op != Op::Present) return;
	Presentation p;
	bool valid = ok && Verify(text, trust, p) && std::string_view(p.game) == request.game &&
	             SameName(p.character, request.character) && (!request.player[0] || std::string_view(p.player) == request.player) &&
	             p.Holds(now) && p.expires - p.issued <= MaxLifetime;
	std::lock_guard lock(lock_);
	if (request.tag != join_) return;  // an earlier join, game or character: never let its token back in
	s_.inflight = false;
	if (valid && s_.player[0] && p.issued <= s_.issued) valid = false;  // a refresh must move forward
	if (!valid) {
		s_.retryAt = s_.refreshAt = now + RetryAfter;
		return;
	}
	Copy(s_.player, p.player);
	s_.issued = p.issued;
	// never sooner than RetryAfter: a near-expiry or skewed reply must not loop
	s_.refreshAt = std::max(p.issued + (p.expires - p.issued) * 3 / 4, now + RetryAfter);
	s_.size = text.copy(s_.out, sizeof(s_.out));
}

// ---- HostSession ----

void HostSession::Reset(uint64_t epoch, bool started) noexcept {
	s_ = {};
	s_.epoch = epoch;
	s_.started = started;
	++generation_;
}

void HostSession::Begin(uint64_t epoch) noexcept {
	std::lock_guard lock(lock_);
	Reset(epoch, true);
}

auto HostSession::Opened(uint64_t epoch, std::string_view game, int64_t expires, int64_t now) noexcept -> bool {
	std::lock_guard lock(lock_);
	if (!s_.started || epoch != s_.epoch || !s_.host.Open(game, expires, now)) return false;
	++generation_;
	return true;
}

auto HostSession::End(char (&token)[MaxToken + 1]) noexcept -> bool {
	std::lock_guard lock(lock_);
	const bool had = s_.started;
	Copy(token, s_.host.Game(std::numeric_limits<int64_t>::min()));
	Reset(s_.epoch + 1, false);
	return had;
}

auto HostSession::Game(char (&out)[MaxToken + 1], uint64_t& generation, int64_t now) noexcept -> bool {
	std::lock_guard lock(lock_);
	generation = generation_;
	const auto game = s_.host.Game(now);
	Copy(out, game);
	return !game.empty();
}

auto HostSession::Offer(Peer peer, std::string_view text, uint64_t tick) noexcept -> bool {
	constexpr uint64_t Gap = 1000;
	std::lock_guard lock(lock_);
	if (!s_.started || !peer || text.empty() || text.size() > MaxText) return false;
	Waiting_* slot = nullptr;
	for (auto& w : s_.waiting) {
		if (w.peer == peer) {
			slot = &w;
			break;
		}
		if (!slot && !w.peer) slot = &w;
	}
	if (!slot || (slot->peer == peer && tick - slot->last < Gap)) return false;
	slot->peer = peer;
	slot->last = tick;
	slot->size = text.copy(slot->text, sizeof(slot->text));
	return true;
}

auto HostSession::Waiting(Peer peer) noexcept -> bool {
	std::lock_guard lock(lock_);
	return std::any_of(std::begin(s_.waiting), std::end(s_.waiting), [&](const Waiting_& w) { return w.peer == peer && w.size; });
}

auto HostSession::Resolve(Peer peer, const Slot& slot, uint32_t unitId, std::string_view name, int64_t now, const Trust& trust) noexcept
    -> Result {
	std::lock_guard lock(lock_);
	auto* w = std::find_if(std::begin(s_.waiting), std::end(s_.waiting), [&](const Waiting_& x) { return x.peer == peer && x.size; });
	if (w == std::end(s_.waiting) || !unitId) return Result::Invalid;
	const std::string_view text(w->text, w->size);
	const Result result = s_.host.Offer(slot, name, text, now, trust);
	w->size = 0;
	if (result != Result::Accepted) return result;
	const Presentation* shown = s_.host.Shown(slot, now);
	Relay relay {unitId, ++s_.serial, shown->expires, shown->looks, {}, {}};
	std::memcpy(relay.title, shown->title, sizeof(relay.title));
	std::memcpy(relay.badge, shown->badge, sizeof(relay.badge));
	Record* record = nullptr;
	for (auto& r : s_.records) {
		if (r.relay.unitId && r.slot == slot) record = &r;
		else if (r.relay.unitId == unitId) r = {};  // a reused unit id: the newer slot's record replaces it
	}
	for (auto& r : s_.records)
		if (!record && !r.relay.unitId) record = &r;
	if (record) *record = {slot, relay};
	Queue(relay);
	return result;
}

void HostSession::Leave(const Slot& slot) noexcept {
	std::lock_guard lock(lock_);
	s_.host.Leave(slot);
	for (auto& r : s_.records) {
		if (!r.relay.unitId || r.slot != slot) continue;
		Queue({r.relay.unitId, ++s_.serial, 0, 0, {}, {}});
		r = {};
	}
}

void HostSession::PeerLeft(Peer peer) noexcept {
	std::lock_guard lock(lock_);
	for (auto& w : s_.waiting)
		if (w.peer == peer) w = {};
}

auto HostSession::Shows(const Slot& slot, int footsteps, int64_t now) noexcept -> bool {
	std::lock_guard lock(lock_);
	return presentation::Shows(s_.host, slot, footsteps, now);
}

auto HostSession::AllowsLook(const Slot& slot, uint32_t unitId, std::string_view look, int64_t now) noexcept -> bool {
	if (!unitId) return false;
	std::lock_guard lock(lock_);
	// Resolve replaces the record on unit-id reuse. Neither the old admission nor
	// a new holder of the same unit id inherits the other's presentation.
	for (const auto& r : s_.records)
		if (r.relay.unitId == unitId && r.slot == slot) return s_.host.Allows(slot, look, now);
	return false;
}

auto HostSession::Wings(const Slot& slot, uint32_t unitId, int back, int64_t now) noexcept -> bool {
	return back == persistence::BackChoice::Wings && AllowsLook(slot, unitId, appearance::AngelicWings, now);
}

auto HostSession::Portal(const Slot& slot, uint32_t unitId, int choice, int64_t now) noexcept -> int {
	using persistence::PortalChoice;
	if (choice != PortalChoice::Wake) return choice;
	return AllowsLook(slot, unitId, appearance::ArchangelsWake, now) ? choice : PortalChoice::Blue;
}

void HostSession::Queue(const Relay& relay) noexcept {
	if (s_.outCount == std::size(s_.out)) {  // drop the oldest: a joining peer still gets every held record
		std::copy(s_.out + 1, s_.out + s_.outCount, s_.out);
		--s_.outCount;
	}
	s_.out[s_.outCount++] = relay;
}

auto HostSession::TakeRelays(Relay* out, size_t cap) noexcept -> size_t {
	std::lock_guard lock(lock_);
	const size_t n = std::min(cap, s_.outCount);
	std::copy_n(s_.out, n, out);
	std::copy(s_.out + n, s_.out + s_.outCount, s_.out);
	s_.outCount -= n;
	return n;
}

auto HostSession::Records(Relay* out, size_t cap, int64_t now) noexcept -> size_t {
	std::lock_guard lock(lock_);
	size_t n = 0;
	for (const auto& r : s_.records)
		if (r.relay.unitId && now < r.relay.expires && n < cap) out[n++] = r.relay;
	return n;
}

// ---- Relays ----

void Relays::Apply(const Relay& relay) noexcept {
	if (!relay.unitId || !IdOk(relay.title) || !IdOk(relay.badge) || relay.expires < 0) return;
	std::lock_guard lock(lock_);
	Relay* slot = nullptr;
	for (auto& r : table_) {
		if (r.unitId == relay.unitId) {
			if (relay.serial <= r.serial) return;  // stale or duplicate
			slot = &r;
			break;
		}
	}
	if (!slot) {
		// A unit this table no longer (or never) held: anything at or below an evicted serial may be older than what
		// was evicted, so it is refused rather than risk bringing back a withdrawn record.
		if (relay.serial <= floor_) return;
		const auto rank = [](const Relay& r) { return !r.unitId ? 0 : !r.expires ? 1 : 2; };
		slot = &table_[0];
		for (auto& r : table_)  // free, else the oldest withdrawal, else the oldest record
			if (rank(r) < rank(*slot) || (rank(r) == rank(*slot) && r.serial < slot->serial)) slot = &r;
		if (slot->unitId) floor_ = std::max(floor_, slot->serial);
	}
	*slot = relay;  // a withdrawal, seen or not, stays as a marker (expires 0) so an older record cannot return
}

auto Relays::Find(uint32_t unitId, int64_t now, Relay& out) noexcept -> bool {
	std::lock_guard lock(lock_);
	for (const auto& r : table_) {
		if (unitId && r.unitId == unitId && now < r.expires) {
			out = r;
			return true;
		}
	}
	return false;
}

// The caller must have a player unit id from the game for this entry. Neither a reporting id nor a name
// in the rendered text identifies that unit. Never take display text or a sprite path from the wire.
auto Relays::ForChat(uint32_t sender, uint32_t local, int64_t now) noexcept -> ChatPrefix {
	if (!sender || sender == UINT32_MAX || !local || local == UINT32_MAX) return {};
	const auto prefix = [](std::string_view title, std::string_view badge) -> ChatPrefix {
		ChatPrefix out {};
		if (title == "genesis_founder") out.title = "[Genesis Founder] ";
		if (badge == "member_1") out.badgeSprite = "PANEL\\pd2r\\member_1";
		if (badge == "member_2") out.badgeSprite = "PANEL\\pd2r\\member_2";
		if (badge == "member_3") out.badgeSprite = "PANEL\\pd2r\\member_3";
		return out;
	};
	if (sender == local) {
		appearance::Account account;
		if (!appearance::Read(account)) return {};
		return prefix(account.Shown(account.title, now), account.Shown(account.badge, now));
	}
	Relay relay {};
	if (!Find(sender, now, relay)) return {};
	return prefix(relay.title, relay.badge);
}

void Relays::Clear() noexcept {  // a new game: serials start again
	std::lock_guard lock(lock_);
	for (auto& r : table_) r = {};
	floor_ = 0;
}

// ---- AccountRefresh ----

auto AccountRefresh::Next(int64_t now) const noexcept -> int64_t {
	appearance::Account account;
	if (!appearance::Read(account)) return std::numeric_limits<int64_t>::max();
	if (account.legacy || account.valid <= account.issued) return now + 300;  // signed out or legacy: poll slowly
	// a window ending sooner than the retry delay (a badge cutoff) renews at its own end; an ended one waits the delay
	const int64_t soon = account.valid > now ? std::min(now + Guest::RetryAfter, account.valid) : now + Guest::RetryAfter;
	return std::max(account.issued + (account.valid - account.issued) * 3 / 4, soon);
}

auto AccountRefresh::Due(int64_t now) noexcept -> bool {
	std::lock_guard lock(lock_);
	appearance::Account account;
	if (inflight_ || !appearance::Read(account)) return false;  // before the launch handoff is read: nothing to renew
	if (!next_) next_ = Next(now);
	if (now < next_) return false;
	inflight_ = true;
	return true;
}

// Only a valid version 1 block or `null` (signed out, owns nothing) replaces the snapshot. Anything else, including a
// body whose block is malformed or stale-shaped but whose legacy `genesis_footsteps` is true, counts as a failed call:
// the legacy grant belongs to the launch handoff alone. A failed call keeps the snapshot, which lapses by its own window.
auto AccountRefresh::Accepts(std::string_view text, appearance::Account& out) noexcept -> bool {
	while (!text.empty() && (text.front() == ' ' || text.front() == '\n' || text.front() == '\r' || text.front() == '\t')) text.remove_prefix(1);
	while (!text.empty() && (text.back() == ' ' || text.back() == '\n' || text.back() == '\r' || text.back() == '\t')) text.remove_suffix(1);
	out = appearance::Parse(text);
	return text == "null" || (!out.legacy && out.valid > out.issued);
}

void AccountRefresh::Replied(std::string_view text, bool ok, int64_t now) noexcept {
	appearance::Account account;
	ok = ok && Accepts(text, account);
	if (ok) appearance::Publish(account);
	std::lock_guard lock(lock_);
	inflight_ = false;
	next_ = ok ? Next(now) : now + Guest::RetryAfter;
}

}  // namespace pd2::presentation
