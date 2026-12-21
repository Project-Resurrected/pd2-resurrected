// The companion link of verified presentation (#3540): one worker thread, one short pipe call per job, bounded queue.
#define NOMINMAX
#include <windows.h>

#include "presentation_link.h"
#include "../character_time.h"
#include "../lan_identity.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <thread>

namespace pd2::presentation::link {
namespace {

constexpr DWORD Timeout = 2000;  // per read or write: a stuck companion delays only this worker
constexpr int64_t RetryAfter = 30;
constexpr size_t MaxJobs = 4, MaxRelays = 16;

enum class Op { GameOpen, GameClose, Present };
struct Job {
	Op op;
	uint64_t epoch;
	char game[MaxToken + 1];
	char character[MaxName + 1];
	char player[MaxToken + 1];
};
struct Guest {
	char game[MaxToken + 1];
	char player[MaxToken + 1];  // the join token of the last presentation; refreshes keep it
	int64_t retryAt, refreshAt;
	bool inflight;
	size_t size;  // a presentation waiting to go to the host
	char out[MaxText];
};

std::mutex g_lock;
std::condition_variable g_wake;
std::array<Job, MaxJobs> g_jobs {};
size_t g_jobCount = 0;
bool g_stop = false;
std::thread* g_worker = nullptr;
wchar_t g_path[128] {};  // \\.\pipe\pd2r-presentation-<id>; empty: no companion this launch
bool g_hosting = false;
Guest g_guest {};
std::array<Relay, MaxRelays> g_relayOut {}, g_relayed {};
size_t g_relayOutCount = 0;

// Under g_lock. A full queue drops the job: the guest retries, and a host without a token leaves account looks off.
auto Enqueue(const Job& job) noexcept -> bool {
	if (!g_worker || g_jobCount == MaxJobs) return false;
	g_jobs[g_jobCount++] = job;
	g_wake.notify_one();
	return true;
}

template <size_t N> void Copy(char (&out)[N], std::string_view s) noexcept {
	const size_t n = s.copy(out, N - 1);
	out[n] = '\0';
}

// One request, one reply, then close. Identification-level impersonation only: the companion learns who calls, nothing more.
auto Call(const char* request, DWORD size, char* reply, DWORD cap) noexcept -> DWORD {
	HANDLE pipe = INVALID_HANDLE_VALUE;
	for (int attempt = 0; attempt < 2 && pipe == INVALID_HANDLE_VALUE; ++attempt) {
		pipe = CreateFileW(g_path, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
		                   FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
		if (pipe == INVALID_HANDLE_VALUE && (GetLastError() != ERROR_PIPE_BUSY || !WaitNamedPipeW(g_path, 500))) return 0;
	}
	if (pipe == INVALID_HANDLE_VALUE) return 0;
	DWORD got = 0;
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
	DWORD sent = 0;
	if (io.hEvent && SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr) &&
	    finish(WriteFile(pipe, request, size, nullptr, &io), sent) && sent == size) {
		ResetEvent(io.hEvent);
		if (!finish(ReadFile(pipe, reply, cap, nullptr, &io), got)) got = 0;
	}
	if (io.hEvent) CloseHandle(io.hEvent);
	CloseHandle(pipe);
	return got;
}

// {"game": "<token>", "expires_at": <seconds>}; other members are skipped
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

void Presented(const Job& job, std::string_view text) noexcept {
	const int64_t now = std::time(nullptr);
	Presentation p;
	const bool ok = Verify(text, Pinned, p) && std::string_view(p.game) == job.game && SameName(p.character, job.character) &&
	                (!job.player[0] || std::string_view(p.player) == job.player) && p.Holds(now) &&
	                p.expires - p.issued <= MaxLifetime;
	std::lock_guard lock(g_lock);
	if (std::string_view(g_guest.game) != job.game) return;  // another game since
	g_guest.inflight = false;
	if (!ok) {
		g_guest.retryAt = g_guest.refreshAt = now + RetryAfter;
		return;
	}
	Copy(g_guest.player, p.player);
	g_guest.refreshAt = p.issued + (p.expires - p.issued) * 3 / 4;
	g_guest.size = text.copy(g_guest.out, sizeof(g_guest.out));
}

void Work() noexcept {
	for (;;) {
		Job job;
		{
			std::unique_lock lock(g_lock);
			g_wake.wait(lock, [] { return g_stop || g_jobCount; });
			if (g_stop) return;
			job = g_jobs[0];
			for (size_t i = 1; i < g_jobCount; ++i) g_jobs[i - 1] = g_jobs[i];
			--g_jobCount;
		}
		char request[256];
		int n = 0;
		if (job.op == Op::GameOpen) n = std::snprintf(request, sizeof(request), R"({"op":"game_open","version":1})");
		else if (job.op == Op::GameClose) n = std::snprintf(request, sizeof(request), R"({"op":"game_close","version":1,"game":"%s"})", job.game);
		else if (job.player[0])
			n = std::snprintf(request, sizeof(request), R"({"op":"presentation","version":1,"game":"%s","character":"%s","player":"%s"})",
			                  job.game, job.character, job.player);
		else
			n = std::snprintf(request, sizeof(request), R"({"op":"presentation","version":1,"game":"%s","character":"%s"})",
			                  job.game, job.character);
		char reply[MaxText];
		const DWORD got = n > 0 && n < static_cast<int>(sizeof(request)) ? Call(request, static_cast<DWORD>(n), reply, sizeof(reply)) : 0;
		const std::string_view text(reply, got);
		if (job.op == Op::GameOpen) {
			std::string_view game;
			int64_t expires = 0;
			if (GameReply(text, game, expires)) lan::OpenPresentation(job.epoch, game, expires);
		} else if (job.op == Op::Present) {
			Presented(job, text);
		}
	}
}

}  // namespace

void Start() noexcept {
	char name[96] {};
	const DWORD n = GetEnvironmentVariableA("PD2R_PRESENTATION_PIPE", name, sizeof(name));
	constexpr std::string_view Prefix = "pd2r-presentation-";
	const std::string_view id = n < sizeof(name) ? std::string_view(name, n) : std::string_view();
	if (!id.starts_with(Prefix) || !ValidToken(id.substr(Prefix.size()))) return;  // absent or malformed: no companion
	std::swprintf(g_path, std::size(g_path), L"\\\\.\\pipe\\%hs", name);
	try {
		g_worker = new std::thread(Work);
	} catch (...) {
		g_path[0] = L'\0';
	}
}

void Stop() noexcept {
	{
		std::lock_guard lock(g_lock);
		g_stop = true;
	}
	g_wake.notify_all();
	if (g_worker) {
		g_worker->join();
		delete g_worker;
		g_worker = nullptr;
	}
}

void OpenGame(uint64_t epoch) noexcept {
	std::lock_guard lock(g_lock);
	g_hosting = true;
	g_relayOutCount = 0;
	Enqueue({Op::GameOpen, epoch, {}, {}, {}});
}

void CloseGame(std::string_view game) noexcept {
	std::lock_guard lock(g_lock);
	g_hosting = false;
	g_relayOutCount = 0;
	g_relayed = {};
	if (!ValidToken(game)) return;
	Job job {Op::GameClose, 0, {}, {}, {}};
	Copy(job.game, game);
	Enqueue(job);
}

void GuestGame(std::string_view game) noexcept {
	std::lock_guard lock(g_lock);
	if (g_hosting || !g_worker || !ValidToken(game) || std::string_view(g_guest.game) == game) return;
	g_guest = {};
	Copy(g_guest.game, game);
}

void GuestLeft() noexcept {
	std::lock_guard lock(g_lock);
	g_guest = {};
	g_relayed = {};
}

auto TakePresentation(char* out, size_t cap) noexcept -> size_t {
	const auto replica = playtime::ReadReplicaCharacter();  // before g_lock: character_time never calls in here
	const std::string_view name(replica.name, strnlen(replica.name, sizeof(replica.name)));
	const int64_t now = std::time(nullptr);
	std::lock_guard lock(g_lock);
	if (g_hosting || !g_guest.game[0]) return 0;
	if (g_guest.size) {
		const size_t size = g_guest.size <= cap ? g_guest.size : 0;
		std::memcpy(out, g_guest.out, size);
		g_guest.size = 0;
		return size;
	}
	if (g_guest.inflight || now < (g_guest.player[0] ? g_guest.refreshAt : g_guest.retryAt) ||
	    !detail::Plain(name, MaxName)) return 0;
	Job job {Op::Present, 0, {}, {}, {}};
	Copy(job.game, g_guest.game);
	Copy(job.character, name);
	Copy(job.player, g_guest.player);
	if (Enqueue(job)) g_guest.inflight = true;
	return 0;
}

void QueueRelay(const Relay& relay) noexcept {
	std::lock_guard lock(g_lock);
	if (g_relayOutCount < MaxRelays) g_relayOut[g_relayOutCount++] = relay;
}

auto TakeRelays(Relay* out, size_t cap) noexcept -> size_t {
	std::lock_guard lock(g_lock);
	const size_t n = g_relayOutCount < cap ? g_relayOutCount : cap;
	std::copy_n(g_relayOut.begin(), n, out);
	g_relayOutCount = 0;
	return n;
}

void Relayed(const Relay& relay) noexcept {
	const auto id = [](const char (&s)[appearance::MaxIdSize + 1]) {
		const size_t n = strnlen(s, sizeof(s));
		return n < sizeof(s) && (n == 0 || appearance::ValidId({s, n}));
	};
	if (!relay.unitId || !id(relay.title) || !id(relay.badge)) return;
	std::lock_guard lock(g_lock);
	Relay* slot = &g_relayed[0];
	for (auto& r : g_relayed) {
		if (r.unitId == relay.unitId) {
			slot = &r;
			break;
		}
		if (r.expires < slot->expires) slot = &r;  // else the soonest to lapse
	}
	*slot = relay;
}

auto Peer(uint32_t unitId, int64_t now, Relay& out) noexcept -> bool {
	std::lock_guard lock(g_lock);
	for (const auto& r : g_relayed) {
		if (r.unitId == unitId && unitId && now < r.expires) {
			out = r;
			return true;
		}
	}
	return false;
}

}  // namespace pd2::presentation::link
