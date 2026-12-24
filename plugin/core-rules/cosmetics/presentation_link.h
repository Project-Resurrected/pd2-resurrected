// core-rules: the moving parts of verified presentation (#3540), free of game memory so the flow check can run them:
// the companion pipe client, the guest's presentation, the host's session, the relayed records and the running
// account's refresh. Protocol: docs/features/cosmetic-rewards.md#verified-presentation.
#pragma once

#include "presentation.h"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string_view>
#include <thread>

namespace pd2::presentation {

// host -> peers: one accepted presentation, or (expires 0) its withdrawal. serial orders them within one game.
#pragma pack(push, 1)
struct Relay {
	uint32_t unitId;
	uint64_t serial;
	int64_t expires;
	uint32_t looks;
	char title[appearance::MaxIdSize + 1];
	char badge[appearance::MaxIdSize + 1];
};
#pragma pack(pop)

enum class Op : uint8_t { GameOpen, GameClose, Present, Grant };
struct Request {
	Op op;
	uint64_t tag;  // GameOpen: the host's game epoch; Present: the guest's join
	char game[MaxToken + 1];
	char character[MaxName + 1];
	char player[MaxToken + 1];
};

// {"game": "<token>", "expires_at": <seconds>}; other members skipped
auto GameReply(std::string_view text, std::string_view& game, int64_t& expires) noexcept -> bool;

// The per-launch companion pipe: one worker, at most four queued requests, one connection per request, 2 s per read
// or write, replies of at most MaxText bytes (MaxGrant for a grant). Replies (empty: failed) and idle ticks (about
// every 5 s) run on the worker thread; callers never wait on the pipe.
class Companion {
public:
	using Reply = std::function<void(const Request&, std::string_view reply, bool ok)>;
	using Tick = std::function<void(Companion&)>;
	~Companion() { Stop(); }
	auto Start(std::string_view pipeName, Reply reply, Tick tick = {}) noexcept -> bool;  // pd2r-presentation-<token>
	void Stop() noexcept;
	auto Running() const noexcept -> bool { return worker_ != nullptr; }
	auto Ask(const Request& request) noexcept -> bool;  // false: no companion or the queue is full

private:
	void Work() noexcept;
	std::mutex lock_;
	std::condition_variable wake_;
	Request jobs_[4] {};
	size_t count_ = 0;
	bool stop_ = false;
	std::thread* worker_ = nullptr;
	wchar_t path_[128] {};
	Reply reply_;
	Tick tick_;
};

// A guest's presentation for the game it joined. Each join (and each leave) starts a new join number; a reply for an
// earlier join, character or game is dropped, so a late reply can never bring back a spent join token.
class Guest {
public:
	void Game(std::string_view game) noexcept;  // the host's token; the same token again changes nothing
	void Left() noexcept;
	// Frame: the presentation to send now (0: none); asks the companion when one is due.
	auto Take(std::string_view character, int64_t now, Companion& companion, char* out, size_t cap) noexcept -> size_t;
	void Replied(const Request& request, std::string_view text, bool ok, int64_t now, const Trust& trust) noexcept;
	auto Join() noexcept -> uint64_t;

	static constexpr int64_t RetryAfter = 30;

private:
	struct State {
		char game[MaxToken + 1] {}, character[MaxName + 1] {}, player[MaxToken + 1] {};
		int64_t issued = 0, retryAt = 0, refreshAt = 0;
		bool inflight = false;
		size_t size = 0;  // a presentation waiting to go to the host
		char out[MaxText] {};
	};
	std::mutex lock_;
	uint64_t join_ = 0;
	State s_ {};
};

// The host's side of one game: the token, offers waiting for their peer to bind, accepted slots and their relays.
class HostSession {
public:
	using Peer = uint64_t;
	auto Begin(uint64_t epoch) noexcept -> void;  // a game started: Opened must name this epoch
	auto Opened(uint64_t epoch, std::string_view game, int64_t expires, int64_t now) noexcept -> bool;
	auto End(char (&token)[MaxToken + 1]) noexcept -> bool;  // the game ended: its token, if one held
	auto Game(char (&out)[MaxToken + 1], uint64_t& generation, int64_t now) noexcept -> bool;

	// A peer's presentation, kept until its peer binds (one a second per peer at most). tick: milliseconds.
	auto Offer(Peer peer, std::string_view text, uint64_t tick) noexcept -> bool;
	auto Waiting(Peer peer) noexcept -> bool;
	// The bound slot of peer: check and take its waiting offer. name: the name the game gives that slot.
	auto Resolve(Peer peer, const Slot& slot, uint32_t unitId, std::string_view name, int64_t now, const Trust& trust) noexcept
	    -> Result;
	void Leave(const Slot& slot) noexcept;  // the slot is gone: withdraw its record; its join token stays spent
	void PeerLeft(Peer peer) noexcept;

	auto Shows(const Slot& slot, int footsteps, int64_t now) noexcept -> bool;
	auto Wings(const Slot& slot, uint32_t unitId, int back, int64_t now) noexcept -> bool;  // a Back choice of Wings, verified
	auto Portal(const Slot& slot, uint32_t unitId, int choice, int64_t now) noexcept -> int;
	auto TakeRelays(Relay* out, size_t cap) noexcept -> size_t;          // new records and withdrawals, for every peer
	auto Records(Relay* out, size_t cap, int64_t now) noexcept -> size_t;  // the held records, for a joining peer

private:
	struct Waiting_ {
		Peer peer;
		uint64_t last;
		size_t size;
		char text[MaxText];
	};
	struct Record {
		Slot slot;
		Relay relay;
	};
	struct State {
		uint64_t epoch = 0, serial = 0;
		bool started = false;
		Host host;
		Waiting_ waiting[MaxSlots] {};
		Record records[MaxSlots] {};
		Relay out[MaxSlots * 2] {};
		size_t outCount = 0;
	};
	auto AllowsLook(const Slot& slot, uint32_t unitId, std::string_view look, int64_t now) noexcept -> bool;
	void Queue(const Relay& relay) noexcept;
	void Reset(uint64_t epoch, bool started) noexcept;
	std::mutex lock_;
	uint64_t generation_ = 0;  // never reset: every change of token is a new generation
	State s_ {};
};

// Both views point to literals. Capture the prefix once for a new player line, never by re-resolving a recycled
// row's old unit id. An empty prefix leaves the entire native line alone.
struct ChatPrefix {
	std::string_view title;
	std::string_view badgeSprite;
};
auto PrefixOf(std::string_view title, std::string_view badge) noexcept -> ChatPrefix;  // display ids; unknown ones show nothing

// The relayed records a client keeps per player, for the name display (#3542). A record older than one already held
// for that player (by serial) is ignored; a withdrawal hides it and stays, seen or not, so an older record for that
// unit cannot return. The table holds MaxSlots units; an evicted unit's serial raises a floor below which unknown
// units are refused. A new game clears them all.
class Relays {
public:
	void Apply(const Relay& relay) noexcept;
	auto Find(uint32_t unitId, int64_t now, Relay& out) noexcept -> bool;
	auto ForChat(uint32_t sender, uint32_t local, int64_t now) noexcept -> ChatPrefix;
	void Clear() noexcept;

private:
	std::mutex lock_;
	Relay table_[MaxSlots] {};
	uint64_t floor_ = 0;  // the highest serial evicted this game
};

// The running account's looks: the companion's `grant` reply replaces the launch grant (#3602). Only a grant that
// verifies, for this device, with a revision not lower than the held one, or exactly `null` (signed out) is taken;
// anything else is a failed call and keeps the snapshot. Worker thread: the device proof blocks.
class AccountRefresh {
public:
	auto Due(int64_t now) noexcept -> bool;  // false while one is in flight or not yet due
	void Replied(std::string_view text, bool ok, int64_t now, const Trust& trust, resurrected::DeviceProof device) noexcept;

	static constexpr int64_t Every = 600;

private:
	std::mutex lock_;
	int64_t next_ = 0;
	bool inflight_ = false;
	auto Next(int64_t now) const noexcept -> int64_t;
};

}  // namespace pd2::presentation
