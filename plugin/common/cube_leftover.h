// Cube leftovers in a hosted game (#2129, #2658): who the host makes a stack's leftover for, how many units come back, and the
// gate for waiting presses. No engine types, so plugin/tests/cube_leftover_check.cpp runs it on the host.
#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>

namespace pd2::cubeleftover {

// The presser, as the host's server thread sees it
enum class Owner : uint8_t {
	Local,    // the host's own player
	Named,    // a remote player whose core-rules named its unit id to the host
	Unknown,  // a remote player with no named peer: the host has no handle to make items for
};

constexpr auto OwnerOf(uint32_t presser, uint32_t local, bool named) noexcept -> Owner {
	return presser == local ? Owner::Local : named ? Owner::Named : Owner::Unknown;
}

// D2R's executor takes every cube item whole, so the transmute may run only when the leftover can come back
constexpr auto MayConsume(Owner owner) noexcept -> bool {
	return owner != Owner::Unknown;
}

// Units to make back for a stack of `original` the row leaves `rest` of, once the executor ran. `now`: that stack's
// quantity if it is still in the cube (0: taken). A kept stack (useitem) is whole, so nothing; one the row cut to its
// output (usetype,..,mod: quantity 1) gets back what it lost.
constexpr auto Back(uint32_t original, uint32_t rest, int32_t now) noexcept -> uint32_t {
	if (now <= 0) {
		return rest;
	}
	return original > static_cast<uint32_t>(now) ? original - static_cast<uint32_t>(now) : 0;
}

// #2899 backstop: a leftover is made back as one stack, which createItem refuses past the source's max stack (D2R's
// GetMaxStack; 0 when unresolved, taken as misc.txt's 50), so such a press is refused before anything is consumed
constexpr auto FitsOneStack(uint32_t rest, int32_t maxStack) noexcept -> bool {
	return rest <= static_cast<uint32_t>(maxStack > 0 ? maxStack : 50);
}

// What the executor hook does with a press (#2658). A row that leaves units of a stack is not run in the press: the whole
// transmute (consume and leftover) runs later in one game-thread job, so a job the SDK drops leaves the stack whole.
enum class Press : uint8_t {
	Run,     // nothing to make back, or already in the job: the executor runs now
	Defer,   // nothing consumed now; the job runs the row again
	Refuse,  // nobody could get the leftover back
};

constexpr auto OnPress(bool leavesUnits, bool inJob, Owner owner, bool localHandle) noexcept -> Press {
	if (!leavesUnits || inJob) {
		return Press::Run;
	}
	if (!MayConsume(owner) || (owner == Owner::Local && !localHandle)) {
		return Press::Refuse;
	}
	return Press::Defer;
}

// The job runs the row again only when the game, the presser's unit and handle are still there (the search then has to
// find the pressed row); otherwise it does nothing and the stack stays whole
constexpr auto JobRuns(bool game, bool player, bool handle) noexcept -> bool {
	return game && player && handle;
}

// Is the cube read through a player handle the presser's? Expect every item the game has in the presser's cube, then
// Found every item the handle's cube lists: unit ids are unique in a game, so another player's cube never holds them.
template <int Capacity>
class SameCube {
public:
	constexpr void Expect(uint32_t id) noexcept {
		if (count_ < Capacity) {
			ids_[count_++] = id;
		}
	}
	constexpr void Found(uint32_t id) noexcept {
		for (int i = 0; i < count_; ++i) {
			if (!seen_[i] && ids_[i] == id) {
				seen_[i] = true;
				++found_;
				return;
			}
		}
	}
	constexpr auto Holds() const noexcept -> bool {
		return count_ > 0 && found_ == count_;
	}

private:
	uint32_t ids_[Capacity] = {};
	bool seen_[Capacity] = {};
	int count_ = 0;
	int found_ = 0;
};

// A job's press can run two rows (a corruption and its outcome): each row's leftovers join the batch, made once at the
// end. False and nothing added when the batch has no room for all of them.
template <class T>
constexpr auto Append(T* batch, int& count, int capacity, const T* found, int n) noexcept -> bool {
	if (n < 0 || count + n > capacity) {
		return false;
	}
	for (int i = 0; i < n; ++i) {
		batch[count++] = found[i];
	}
	return true;
}

// The time of a press, in ms
inline auto Now() noexcept -> int64_t {
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// The presses between the executor hook and their jobs, one at a time for each player of each game (#2141). `game` is its
// d2r::GameNumber, so a press of a game that ended holds nobody up in a new one; the job checks the number too. The loader
// may drop a queued job without an event: a press that waited longer than WaitMs gives its place to a new one, and its own
// job, were it to run after all, finds nothing.
template <class Request>
class Gate {
public:
	static constexpr int64_t WaitMs = 1000;
	static constexpr int Slots = 64;  // presses wait for one game update, so this many players must press at once to fill it

	// The ticket for the press's job; 0 when the player's last press still waits
	auto Begin(int32_t game, uint32_t player, int64_t now, const Request& request) noexcept -> uint32_t {
		const std::lock_guard<std::mutex> lock(lock_);
		Slot* pick = nullptr;
		for (Slot& slot : slots_) {
			const bool waits = slot.ticket != 0 && now - slot.pressed <= WaitMs;
			if (slot.ticket != 0 && slot.game == game && slot.player == player) {
				if (waits) {
					return 0;
				}
				pick = &slot;  // its own old press, so no second job of this player runs
				break;
			}
			if (pick == nullptr && !waits) {
				pick = &slot;
			}
		}
		if (pick == nullptr) {
			return 0;
		}
		last_ = last_ == UINT32_MAX ? 1 : last_ + 1;
		*pick = {last_, game, player, now, request};
		return last_;
	}
	// The job's press, which waits no more; nothing when a later press took its place. Also for a job that was not queued.
	auto Take(uint32_t ticket) noexcept -> std::optional<Request> {
		const std::lock_guard<std::mutex> lock(lock_);
		for (Slot& slot : slots_) {
			if (ticket != 0 && slot.ticket == ticket) {
				slot.ticket = 0;
				return slot.request;
			}
		}
		return std::nullopt;
	}

private:
	struct Slot {
		uint32_t ticket = 0;  // 0: free
		int32_t game = 0;
		uint32_t player = 0;
		int64_t pressed = 0;
		Request request {};
	};
	std::mutex lock_;
	Slot slots_[Slots] {};
	uint32_t last_ = 0;
};

}  // namespace pd2::cubeleftover
