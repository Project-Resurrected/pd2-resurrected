// core-rules, core-events, core-ui: how long a TCP/IP guest asks its host for a plugin channel after it enters a game (#4068).
// One try runs per UI frame. A limit in tries ends sooner the faster the guest's screen draws: 600 were 10 seconds at 60
// frames a second, but 2.5 at 240, less than a slow host or one handshake that times out can take. The features behind
// that channel then stayed off for the guest until the next game.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>

namespace pd2 {

class ConnectTime {
public:
	static constexpr uint64_t Limit = 30'000;  // ms

	static auto Now() noexcept -> uint64_t {
		using namespace std::chrono;
		return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
	}

	void Start(uint64_t now = Now()) noexcept { until_ = now + Limit; }
	auto Left(uint64_t now = Now()) const noexcept -> bool { return now < until_; }

private:
	std::atomic<uint64_t> until_ {0};
};

}  // namespace pd2
