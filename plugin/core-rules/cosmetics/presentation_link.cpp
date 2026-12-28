// Verified presentation (#3540): the companion pipe, guest, host session, relays and account refresh.
#define NOMINMAX
#include <windows.h>

#include "presentation_link.h"
#include "pipe_client.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <limits>

namespace pd2::presentation {
namespace {

constexpr std::string_view PipePrefix = "pd2r-presentation-";

template <size_t N> void Copy(char (&out)[N], std::string_view s) noexcept {
	out[s.copy(out, N - 1)] = '\0';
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
	if (worker_ || !pipe::Path(pipeName, PipePrefix, path_)) return false;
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
		case Op::Grant: n = std::snprintf(request, sizeof(request), R"({"op":"grant","version":1})"); break;
		case Op::Present:
			n = job.player[0] ? std::snprintf(request, sizeof(request),
			                                  R"({"op":"presentation","version":1,"game":"%s","character":"%s","player":"%s"})",
			                                  job.game, job.character, job.player)
			                  : std::snprintf(request, sizeof(request), R"({"op":"presentation","version":1,"game":"%s","character":"%s"})",
			                                  job.game, job.character);
			break;
		}
		char reply[resurrected::MaxGrant];
		const DWORD cap = job.op == Op::Grant ? resurrected::MaxGrant : MaxText;
		const DWORD got = n > 0 && n < static_cast<int>(sizeof(request)) ? pipe::Call(path_, request, static_cast<DWORD>(n), reply, cap) : 0;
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
	if (s_.inflight || now < (s_.player[0] ? s_.refreshAt : s_.retryAt) || !resurrected::Plain(character, MaxName)) return 0;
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

// ---- GameOpening ----

void GameOpening::Begin(uint64_t epoch) noexcept {
	std::lock_guard lock(lock_);
	epoch_ = epoch;
	retryAt_ = 0;
	wanted_ = true;
	inflight_ = false;
}

void GameOpening::End() noexcept {
	std::lock_guard lock(lock_);
	wanted_ = false;
}

auto GameOpening::Due(int64_t now, uint64_t& epoch) noexcept -> bool {
	std::lock_guard lock(lock_);
	if (!wanted_ || inflight_ || now < retryAt_) return false;
	inflight_ = true;
	epoch = epoch_;
	return true;
}

void GameOpening::Replied(uint64_t epoch, bool opened, int64_t now) noexcept {
	std::lock_guard lock(lock_);
	if (epoch != epoch_) return;
	inflight_ = false;
	if (opened) wanted_ = false;
	else retryAt_ = now + RetryAfter;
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
	const Result result = Accept(slot, unitId, name, {w->text, w->size}, now, trust);
	w->size = 0;
	return result;
}

auto HostSession::Own(uint32_t unitId, std::string_view name, std::string_view text, int64_t now, const Trust& trust) noexcept -> Result {
	std::lock_guard lock(lock_);
	return unitId ? Accept(HostSlot, unitId, name, text, now, trust) : Result::Invalid;
}

auto HostSession::Accept(const Slot& slot, uint32_t unitId, std::string_view name, std::string_view text, int64_t now,
                         const Trust& trust) noexcept -> Result {
	const Result result = s_.host.Offer(slot, name, text, now, trust);
	if (result != Result::Accepted) return result;
	Relay relay {unitId, ++s_.serial, static_cast<uint16_t>(text.size()), {}};
	text.copy(relay.text, sizeof(relay.text));
	Record* record = nullptr;
	for (auto& r : s_.records) {
		if (r.relay.unitId && r.slot == slot) record = &r;
		else if (r.relay.unitId == unitId) r = {};  // a reused unit id: the newer slot's record replaces it
	}
	for (auto& r : s_.records)
		if (!record && !r.relay.unitId) record = &r;
	if (record) *record = {slot, s_.host.Shown(slot, now)->expires, relay};
	Queue(relay);
	return result;
}

void HostSession::Leave(const Slot& slot) noexcept {
	std::lock_guard lock(lock_);
	s_.host.Leave(slot);
	for (auto& r : s_.records) {
		if (!r.relay.unitId || r.slot != slot) continue;
		Queue({r.relay.unitId, ++s_.serial, 0, {}});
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
		if (r.relay.unitId && now < r.expires && n < cap) out[n++] = r.relay;
	return n;
}

// ---- Relays ----

void Relays::Open(std::string_view game) noexcept {
	if (!ValidToken(game)) return;
	{
		std::lock_guard lock(lock_);
		if (std::string_view(game_) == game) return;
	}
	Clear();
	std::lock_guard lock(lock_);
	Copy(game_, game);
}

void Relays::Apply(const Relay& relay, const Trust& trust) noexcept {
	if (!relay.unitId || relay.size > MaxText) return;
	Entry next {relay.unitId, relay.serial, relay.size != 0, {}};
	// Outside the lock: the signature check is the slow part, and the frame reads this table.
	if (next.held && (!Verify(relay.Text(), trust, next.shown) || next.shown.expires - next.shown.issued > MaxLifetime)) return;
	std::lock_guard lock(lock_);
	if (!game_[0] || (next.held && std::string_view(next.shown.game) != game_)) return;
	Entry* slot = nullptr;
	for (auto& e : table_)
		if (e.unitId == relay.unitId) slot = &e;
	// Stale or duplicate. A unit this table no longer (or never) held: anything at or below an evicted serial may be
	// older than what was evicted, so it is refused rather than risk bringing back a withdrawn record.
	if (relay.serial <= (slot ? slot->serial : floor_)) return;
	if (next.held) {
		const std::string_view player = next.shown.player;
		if (slot && player == slot->shown.player && next.shown.issued <= slot->shown.issued) return;  // a refresh must move forward
		const Bound* owner = nullptr;
		for (size_t i = 0; i < boundCount_; ++i)
			if (player == bound_[i].player) owner = &bound_[i];
		if (owner ? owner->unitId != relay.unitId : boundCount_ == MaxSpent) return;
		if (!owner) {
			Copy(bound_[boundCount_].player, player);
			bound_[boundCount_++].unitId = relay.unitId;
		}
	} else if (slot) {
		next.shown = slot->shown;  // held false: only its token and time still count
	}
	if (!slot) {
		const auto rank = [](const Entry& e) { return !e.unitId ? 0 : !e.held ? 1 : 2; };
		slot = &table_[0];
		for (auto& e : table_)  // free, else the oldest withdrawal, else the oldest record
			if (rank(e) < rank(*slot) || (rank(e) == rank(*slot) && e.serial < slot->serial)) slot = &e;
		if (slot->unitId) floor_ = std::max(floor_, slot->serial);
	}
	*slot = next;  // a withdrawal, seen or not, stays as a marker so an older record cannot return
}

auto Relays::Allows(uint32_t unitId, std::string_view name, std::string_view look, int64_t now) noexcept -> bool {
	std::lock_guard lock(lock_);
	return std::any_of(std::begin(table_), std::end(table_),
	                   [&](const Entry& e) { return e.unitId == unitId && e.Holds(name, now) && e.shown.Has(look); });
}

auto Relays::Allows(std::string_view name, std::string_view look, int64_t now) noexcept -> bool {
	std::lock_guard lock(lock_);
	return std::any_of(std::begin(table_), std::end(table_),
	                   [&](const Entry& e) { return e.Holds(name, now) && e.shown.Has(look); });
}

auto PrefixOf(std::string_view title, std::string_view badge) noexcept -> ChatPrefix {
	ChatPrefix out {appearance::TitleText(title), {}};
	if (badge == "member_1") out.badgeSprite = "PANEL\\pd2r\\member_1";
	if (badge == "member_2") out.badgeSprite = "PANEL\\pd2r\\member_2";
	if (badge == "member_3") out.badgeSprite = "PANEL\\pd2r\\member_3";
	return out;
}

// The caller must have a player unit id from the game for this entry, and the name the line shows beside it: the
// record must be signed for that name. Never take display text or a sprite path from the wire.
auto Relays::ForChat(uint32_t sender, std::string_view name, uint32_t local, int64_t now) noexcept -> ChatPrefix {
	if (!sender || sender == UINT32_MAX || !local || local == UINT32_MAX) return {};
	if (sender == local) {
		appearance::Account account;
		if (!appearance::TryRead(account)) return {};
		return PrefixOf(account.Shown(account.title, now), account.Shown(account.badge, now));
	}
	// Chat runs inside a network wrapper, which must never wait for a relay update.
	std::unique_lock lock(lock_, std::try_to_lock);
	if (!lock) return {};
	for (const auto& e : table_)
		if (e.unitId == sender && e.Holds(name, now)) return PrefixOf(e.shown.title, e.shown.badge);
	return {};
}

void Relays::Clear() noexcept {  // serials start again with the next game
	std::lock_guard lock(lock_);
	game_[0] = '\0';
	for (auto& e : table_) e = {};
	for (auto& b : bound_) b = {};
	boundCount_ = 0;
	floor_ = 0;
}

// ---- AccountRefresh ----

// Every ten minutes, or when the next timed entry ends, but never sooner than the retry delay.
auto AccountRefresh::Next(int64_t now) const noexcept -> int64_t {
	appearance::Account account;
	appearance::Read(account);
	int64_t next = now + Every;
	const auto ends = [&](int64_t until) {
		if (until > now) next = std::min(next, until);
	};
	for (const auto& look : account.looks) ends(look.until);
	ends(account.title.until), ends(account.badge.until);
	return std::max(next, now + Guest::RetryAfter);
}

auto AccountRefresh::Due(int64_t now) noexcept -> bool {
	std::lock_guard lock(lock_);
	appearance::Account account;
	if (inflight_ || !appearance::Read(account)) return false;  // before the launch grant is read: nothing to renew
	if (!next_) next_ = Next(now);
	if (now < next_) return false;
	inflight_ = true;
	return true;
}

void AccountRefresh::Replied(std::string_view text, bool ok, int64_t now, const Trust& trust,
                             resurrected::DeviceProof device) noexcept {
	appearance::Account held, account;  // account: owns nothing, as `null` says
	appearance::Read(held);
	ok = ok && (text == "null" || (VerifyGrant(text, trust, device, account) == resurrected::GrantResult::Verified &&
	                               account.revision >= held.revision));
	if (ok) appearance::Publish(account);
	std::lock_guard lock(lock_);
	inflight_ = false;
	next_ = ok ? Next(now) : now + Guest::RetryAfter;
}

}  // namespace pd2::presentation
