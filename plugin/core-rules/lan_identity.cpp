// The SDK supplies authoritative peers after placement. The native endpoint
// and allocation hooks bridge the pre-placement gap measured in #2802.
#define NOMINMAX
#include <winsock2.h>
#include <iphlpapi.h>
#include <bcrypt.h>
#include <sddl.h>

#include "lan_identity.h"
#include "cosmetics/choices.h"
#include "cosmetics/presentation_glue.h"
#include "mod_resources.h"
#include "combat_stats.h"
#include "chat_commands.h"
#include "guest_chat_reply.h"
#include "host_game.h"
#include "image_gate.h"
#include "sig_hook.h"
#include "socket_rules.h"

#include <D2RLPlugin/network.h>
#include <D2RLPlugin/threads.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <ctime>
#include <fstream>
#include <mutex>
#include <thread>
#include <vector>

namespace pd2::lan {
namespace {

namespace net = D2RL::Network;
using d2r::At;
using d2r::Game;
using d2r::Unit;
using persistence::HomeIdentity;
using Endpoint = void (*)(void*, uint64_t, uint32_t, uint16_t) noexcept;
using Allocate = void (*)(void*, uint64_t) noexcept;

constexpr uint32_t InvalidClient = net::InvalidClientCommandClientId;
constexpr uint16_t GamePort = 4000;
constexpr uint64_t Lifetime = 8000;
constexpr uint32_t Loopback = 0x0100007f;
constexpr Ticket Empty {};
constexpr size_t MaxText = 256;

#pragma pack(push, 1)
struct Frame {
	uint8_t action;
	uint16_t port;
	std::array<uint8_t, 16> profile;
	std::array<uint8_t, 16> character;
	Digest digest;
	Ticket token;
};
#pragma pack(pop)
static_assert(sizeof(Frame) == 83);

struct Admission {
	Frame grant {};
	DWORD relayPid {};
	uint64_t deadline {};
	void* provider {};
	uint64_t key {};
	uint32_t client = InvalidClient;
	bool consumed {};
	bool retired {};
	Unit* unit {};
	uint32_t unitId {};
	net::PeerHandle peer {};
	net::ChannelHandle channel {};
	D2RL::PlayerHandle peerPlayer = D2RL::InvalidPlayerHandle;
	int aura = -1;
	int footsteps = -1;  // the requested account footsteps look; shown only as the presentation session allows
	int portal = -1;
	int back = -1;  // the requested Back choice; Wings shows only as the presentation session allows
};
struct Request {
	net::ChannelHandle channel;
	net::PeerHandle peer;
	uint64_t deadline;
	uint64_t serial;
	D2RL::PlayerHandle player;
	uint32_t size;
	char text[MaxText];
};

std::mutex g_lock;
std::mutex g_allocateLock;
std::array<Admission, 32> g_admissions {};
std::array<Request, 16> g_requests {};
Game* g_game = nullptr;
uint16_t g_gameId = 0;
Unit* g_progressHost = nullptr;
HomeIdentity g_progressHostIdentity {};
char g_hostName[16] {};  // the host's own player, as the game names its client
uint32_t g_hostUnit = 0;
persistence::ProgressSession g_progressSession {};
bool g_hadGuest = false;
uint64_t g_epoch = 0;
void* g_provider = nullptr;
bool g_providerAmbiguous = false;
uint64_t g_nextRequest = 0;
HANDLE g_stop = nullptr;
HANDLE g_pipe = INVALID_HANDLE_VALUE;
std::thread* g_worker = nullptr;
std::atomic<bool> g_requested = false;
std::atomic<bool> g_required = false;
Endpoint g_endpoint = nullptr;
Allocate g_allocate = nullptr;
BCRYPT_ALG_HANDLE g_sha = nullptr;
const D2RL::NetworkService* g_network = nullptr;
const D2RL::ThreadService* g_threads = nullptr;

auto Uuid(const std::array<uint8_t, 16>& bytes) noexcept -> bool {
	return (bytes[6] & 0xf0) == 0x40 && (bytes[8] & 0xc0) == 0x80;
}

void FormatUuid(const std::array<uint8_t, 16>& bytes, char* out) noexcept {
	constexpr char Hex[] = "0123456789abcdef";
	for (size_t i = 0; i < bytes.size(); ++i) {
		if (i == 4 || i == 6 || i == 8 || i == 10) *out++ = '-';
		*out++ = Hex[bytes[i] >> 4];
		*out++ = Hex[bytes[i] & 15];
	}
	*out = '\0';
}

void IdentityOf(const Admission& entry, HomeIdentity& identity) noexcept {
	FormatUuid(entry.grant.profile, identity.account);
	FormatUuid(entry.grant.character, identity.key);
}

auto IsBindRequest(const char* text) noexcept -> bool {
	return std::strncmp(text, TimeBindPrefix, sizeof(TimeBindPrefix) - 1) == 0;
}

// Shown to a bound guest at once. Anything else waits for its move (BindMover).
auto IsDisplay(const char* text, uint32_t size) noexcept -> bool {
	const bool time = std::strncmp(text, TimeDisplayPrefix, sizeof(TimeDisplayPrefix) - 1) == 0;
	const bool combat = size == pd2::combat::EnvelopeSize &&
	                    std::memcmp(text, pd2::combat::DisplayPrefix, sizeof(pd2::combat::DisplayPrefix) - 1) == 0;
	return time || combat || IsCosmeticDisplay(text, size) || guestchat::Parse(text);
}

void Expire() noexcept {
	const uint64_t now = GetTickCount64();
	for (auto& entry : g_admissions) {
		if (!entry.consumed && entry.deadline < now) entry = {};
	}
	for (auto& request : g_requests) {
		if (request.deadline < now) request = {};
	}
}

// A consumed grant remains available to the synchronous native parser. A concurrent
// retirement invalidates its future commands and takes effect once that parse returns.
void Retire(Admission& entry) noexcept {
	presentation::link::Session().Leave(entry.grant.token);  // its join token stays spent
	if (entry.consumed && !entry.unit) entry.retired = true;
	else entry = {};
}

void PruneClosedBackends() noexcept;

auto Handoff(const Frame& frame, DWORD relayPid) noexcept -> unsigned char {
	std::lock_guard lock(g_lock);
	if (!g_required || !g_game || g_providerAmbiguous || frame.port == 0 || frame.token == Empty || relayPid == 0) return 0;
	Expire();
	if (frame.action == 3) {
		for (const auto& entry : g_admissions) {
			if (entry.grant.token == frame.token && entry.grant.port == frame.port && entry.relayPid == relayPid &&
			    entry.grant.profile == frame.profile && entry.grant.character == frame.character &&
			    entry.grant.digest == frame.digest && entry.unit && !entry.retired) return 1;
		}
		return 0;
	}
	if (frame.action == 2) {
		for (auto& entry : g_admissions) {
			if (entry.grant.token == frame.token && entry.grant.port == frame.port && entry.relayPid == relayPid) {
				Retire(entry);
				break;
			}
		}
		return 1;
	}
	if (frame.action != 1 || !Uuid(frame.profile) || !Uuid(frame.character)) return 0;
	Admission* empty = nullptr;
	for (auto& entry : g_admissions) {
		if (entry.grant.port == frame.port || entry.grant.token == frame.token) return 0;
		if (!empty && entry.grant.token == Empty) empty = &entry;
	}
	if (!empty) return 0;
	*empty = {frame, relayPid, GetTickCount64() + Lifetime};
	return 1;
}

auto WaitIo(OVERLAPPED& io, DWORD& transferred) noexcept -> bool {
	const HANDLE events[] = {g_stop, io.hEvent};
	if (WaitForMultipleObjects(2, events, FALSE, 2000) == WAIT_OBJECT_0 + 1) {
		return GetOverlappedResult(g_pipe, &io, &transferred, FALSE) != FALSE;
	}
	CancelIoEx(g_pipe, &io);
	GetOverlappedResult(g_pipe, &io, &transferred, TRUE);
	return false;
}

void Serve() noexcept {
	HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	if (!event) return;
	while (WaitForSingleObject(g_stop, 0) == WAIT_TIMEOUT) {
		OVERLAPPED io {};
		io.hEvent = event;
		DWORD count = 0;
		ResetEvent(event);
		const BOOL connected = ConnectNamedPipe(g_pipe, &io);
		const DWORD error = connected ? ERROR_SUCCESS : GetLastError();
		if (connected || error == ERROR_PIPE_CONNECTED || (error == ERROR_IO_PENDING && WaitIo(io, count))) {
			DWORD pid = 0;
			Frame frame {};
			ResetEvent(event);
			const BOOL received = ReadFile(g_pipe, &frame, sizeof(frame), &count, &io);
			if ((received || (GetLastError() == ERROR_IO_PENDING && WaitIo(io, count))) &&
			    count == sizeof(frame) && GetNamedPipeClientProcessId(g_pipe, &pid)) {
				const auto reply = Handoff(frame, pid);
				ResetEvent(event);
				if (!WriteFile(g_pipe, &reply, sizeof(reply), &count, &io) && GetLastError() == ERROR_IO_PENDING) {
					WaitIo(io, count);
				}
				// Keep this instance alive until the client has read its receipt and closed.
				char end;
				ResetEvent(event);
				if (!ReadFile(g_pipe, &end, 1, &count, &io) && GetLastError() == ERROR_IO_PENDING) {
					WaitIo(io, count);
				}
			}
		}
		DisconnectNamedPipe(g_pipe);
		PruneClosedBackends();
	}
	CloseHandle(event);
}

auto OpenPipe(const std::string& name) -> HANDLE {
	HANDLE token = nullptr;
	if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return INVALID_HANDLE_VALUE;
	alignas(TOKEN_USER) uint8_t storage[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE] {};
	DWORD size = 0;
	const bool found = GetTokenInformation(token, TokenUser, storage, sizeof(storage), &size) != FALSE;
	CloseHandle(token);
	LPWSTR sid = nullptr;
	if (!found || !ConvertSidToStringSidW(reinterpret_cast<const TOKEN_USER*>(storage)->User.Sid, &sid)) {
		return INVALID_HANDLE_VALUE;
	}
	wchar_t acl[280];
	swprintf_s(acl, L"D:P(A;;0x12019f;;;%ls)", sid);
	LocalFree(sid);
	PSECURITY_DESCRIPTOR descriptor = nullptr;
	if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(acl, SDDL_REVISION_1, &descriptor, nullptr)) {
		return INVALID_HANDLE_VALUE;
	}
	SECURITY_ATTRIBUTES security {sizeof(security), descriptor, FALSE};
	const std::wstring path = L"\\\\.\\pipe\\" + std::wstring(name.begin(), name.end());
	const HANDLE result = CreateNamedPipeW(path.c_str(),
	    PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
	    PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_REJECT_REMOTE_CLIENTS, 1, 128, 128, 0, &security);
	LocalFree(descriptor);
	return result;
}

class Connections {
public:
	Connections() {
		ULONG bytes = 0;
		GetExtendedTcpTable(nullptr, &bytes, FALSE, AF_INET, TCP_TABLE_OWNER_PID_CONNECTIONS, 0);
		if (!bytes || bytes > 1024 * 1024) return;
		buffer_.resize(bytes);
		if (GetExtendedTcpTable(buffer_.data(), &bytes, FALSE, AF_INET, TCP_TABLE_OWNER_PID_CONNECTIONS, 0) != NO_ERROR) {
			buffer_.clear();
		}
	}

	auto Available() const noexcept -> bool { return !buffer_.empty(); }

	auto Owner(uint16_t port) const noexcept -> DWORD {
		if (!Available()) return 0;
		const auto* table = reinterpret_cast<const MIB_TCPTABLE_OWNER_PID*>(buffer_.data());
		for (DWORD i = 0; i < table->dwNumEntries; ++i) {
			const auto& row = table->table[i];
			if (row.dwState == MIB_TCP_STATE_ESTAB && row.dwLocalAddr == Loopback && row.dwRemoteAddr == Loopback &&
			    ntohs(static_cast<uint16_t>(row.dwLocalPort)) == port &&
			    ntohs(static_cast<uint16_t>(row.dwRemotePort)) == GamePort) return row.dwOwningPid;
		}
		return 0;
	}

private:
	std::vector<uint8_t> buffer_;
};

void PruneClosedBackends() noexcept {
	try {
		std::lock_guard lock(g_lock);
		Expire();
		if (!std::any_of(g_admissions.begin(), g_admissions.end(), [](const Admission& a) { return a.unit != nullptr; })) return;
		const Connections connections;
		if (!connections.Available()) return;
		for (auto& admission : g_admissions) {
			if (admission.unit && connections.Owner(admission.grant.port) != admission.relayPid) Retire(admission);
		}
	} catch (...) {
	}
}

auto NativeOwner(uint16_t port) noexcept -> DWORD {
	// The dispatcher supplies the accepted endpoint. Windows confirms the
	// connecting process owns the client half of that same TCP connection.
	try {
		return Connections{}.Owner(port);
	} catch (...) {
		return 0;
	}
}

void OnEndpoint(void* provider, uint64_t key, uint32_t ip, uint16_t port) noexcept {
	if (g_required && provider && key) {
		std::lock_guard lock(g_lock);
		Expire();
		if (g_game) {
			if (!g_provider) g_provider = provider;
			else if (g_provider != provider) g_providerAmbiguous = true;
		}
		if (g_game && !g_providerAmbiguous && (ip == 0x7f000001 || ip == Loopback) && port) {
			for (auto& entry : g_admissions) {
				if (entry.provider == provider && entry.key == key) Retire(entry);
			}
			for (auto& entry : g_admissions) {
				if (entry.grant.port == port && !entry.provider && entry.relayPid == NativeOwner(port)) {
					entry.provider = provider;
					entry.key = key;
					break;
				}
			}
		}
	}
	g_endpoint(provider, key, ip, port);
}

void OnAllocate(void* native, uint64_t key) noexcept {
	if (!g_required || !native) {
		g_allocate(native, key);
		return;
	}
	std::lock_guard serialize(g_allocateLock);
	constexpr size_t LastClient = 0x40398;
	const auto before = At<uint32_t>(native, LastClient);
	uint64_t epoch;
	void* provider;
	Ticket token {};
	{
		std::lock_guard lock(g_lock);
		Expire();
		epoch = g_epoch;
		provider = g_provider;
		if (provider && !g_providerAmbiguous && key) {
			for (const auto& entry : g_admissions) {
				if (entry.provider == provider && entry.key == key && entry.client == InvalidClient) {
					token = entry.grant.token;
					break;
				}
			}
		}
	}
	g_allocate(native, key);
	const auto after = At<uint32_t>(native, LastClient);
	if (token == Empty || after == before || after == 0 || after == InvalidClient) return;
	std::lock_guard lock(g_lock);
	Expire();
	if (g_epoch != epoch || g_provider != provider || g_providerAmbiguous) return;
	for (auto& entry : g_admissions) {
		if (entry.client == after) Retire(entry);
	}
	for (auto& entry : g_admissions) {
		if (entry.grant.token == token && entry.client == InvalidClient) {
			entry.client = after;
			break;
		}
	}
}

auto GateHooks(const D2RL::PluginContext* context) noexcept -> bool {
	constexpr uint8_t EndpointEntry[] {0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x6c,0x24,0x20,0x41,0x54,0x41,0x56};
	constexpr uint8_t AllocateEntry[] {0x48,0x89,0x54,0x24,0x10,0x55,0x56,0x57,0x48,0x8b,0xec,0x48,0x81,0xec,0x80,0,0,0};
	return sigscan::HookBySignature(context, "LAN native endpoint",
	    "48 89 5c 24 18 48 89 6c 24 20 41 54 41 56 41 57 48 83 ec 30 45 0f b7 f1 48 c7 44 24 20 00 00 00 00 45 8b f8 4c 8b e2 48 8b e9 e8",
	    0, EndpointEntry, sizeof(EndpointEntry), OnEndpoint, &g_endpoint) &&
	    sigscan::HookBySignature(context, "LAN client allocation",
	    "83 b9 38 00 02 00 02 48 8b fa 48 8b f1 0f 85 ?? ?? ?? ?? 48 85 d2 0f 84 ?? ?? ?? ?? 48 8b 91 48 00 02 00",
	    -18, AllocateEntry, sizeof(AllocateEntry), OnAllocate, &g_allocate);
}

void ResolvePeer(const D2RL::PluginContext* context, void* token) noexcept {
	const auto serial = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(token));
	Request copy {};
	{
		std::lock_guard lock(g_lock);
		Expire();
		for (const auto& pending : g_requests) {
			if (pending.serial == serial) copy = pending;
		}
	}
	if (copy.peer == net::InvalidPeerHandle) return;
	D2RL::PlayerHandle player {};
	const bool resolved = g_network->getPeerPlayer(context, copy.channel, copy.peer, &player) == net::Result::Success &&
	                      player != D2RL::InvalidPlayerHandle;
	Ticket ticket {};
	HomeIdentity identity {};
	uint32_t client = InvalidClient;
	uint32_t unit = 0;
	const bool display = IsDisplay(copy.text, copy.size);
	{
		std::lock_guard lock(g_lock);
		for (auto& pending : g_requests) {
			if (pending.serial != serial) continue;
			if (!resolved) {
				pending = {};
				break;
			}
			pending.player = player;
			if (!display && IsBindRequest(copy.text)) break;
			for (const auto& entry : g_admissions) {
				if (!entry.retired && entry.unit && entry.peer == copy.peer && entry.peerPlayer == player) {
					ticket = entry.grant.token;
					client = entry.client;
					unit = entry.unitId;
					IdentityOf(entry, identity);
					if (display) pending = {};  // a command stays until the guest moves (BindMover)
					break;
				}
			}
			// One request per peer waits for a move, as BindMover refuses two: a command goes before an unbound guest's display.
			if (display && ticket == Empty && std::any_of(g_requests.begin(), g_requests.end(), [&](const Request& other) {
				    return other.peer == copy.peer && other.serial != serial;
			    })) {
				pending = {};
			}
			break;
		}
	}
	if (ticket == Empty) return;
	if (display) {
		QueueBoundHostChat(context, client, unit, ticket, identity, copy.text, copy.size);
	} else {
		// The guest cannot show its own "move" line (#3433), and a message for it would replace the waiting command.
		char hint[guestchat::MaxText];
		const uint32_t size = guestchat::Format({guestchat::Reply::Waiting}, hint);
		QueueBoundHostChat(context, client, unit, ticket, identity, hint, size);
	}
}

// Game thread: check each waiting presentation against the slot its peer is bound to, with the name the game gives that
// slot. An unbound peer's offer waits; BindMover queues this again once the peer binds.
void ResolveOffers(const D2RL::PluginContext* context, void* = nullptr) noexcept {
	auto& session = presentation::link::Session();
	Game* game;
	uint16_t gameId;
	std::array<net::PeerHandle, 16> peers {};
	std::array<net::ChannelHandle, 16> channels {};
	size_t count = 0;
	{
		std::lock_guard lock(g_lock);
		game = g_game;
		gameId = g_gameId;
		for (const auto& entry : g_admissions)
			if (!entry.retired && entry.unit && entry.peer != net::InvalidPeerHandle && session.Waiting(entry.peer)) {
				channels[count] = entry.channel;
				peers[count++] = entry.peer;
			}
	}
	if (!game || !count || d2r::HostGameById(gameId).game != game) return;
	const auto getUnit = d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit);
	for (size_t k = 0; k < count; ++k) {
		D2RL::PlayerHandle player {};
		if (g_network->getPeerPlayer(context, channels[k], peers[k], &player) != net::Result::Success ||
		    player == D2RL::InvalidPlayerHandle) continue;
		Admission bound {};
		{
			std::lock_guard lock(g_lock);
			for (const auto& entry : g_admissions)
				if (!entry.retired && entry.unit && entry.peer == peers[k] && entry.peerPlayer == player) bound = entry;
		}
		if (bound.grant.token == Empty) continue;
		void* client = nullptr;
		auto* record = At<void*>(game, d2r::rva::GameClients);
		for (unsigned i = 0; record && i < 16; ++i, record = At<void*>(record, d2r::rva::ClientNext)) {
			if (At<uint32_t>(record, 0) == bound.client) {
				client = record;
				break;
			}
		}
		if (!client || getUnit(client, 0) != bound.unit || At<uint32_t>(bound.unit, d2r::rva::UnitIdField) != bound.unitId) continue;
		char name[16] {};
		std::memcpy(name, static_cast<const char*>(client) + d2r::rva::ClientName, sizeof(name) - 1);
		// Retire may have run meanwhile: accept only for an admission still bound to this peer and slot, under the
		// same lock Retire takes before it withdraws the slot.
		std::lock_guard lock(g_lock);
		if (g_game != game) return;
		const bool live = std::any_of(g_admissions.begin(), g_admissions.end(), [&](const Admission& entry) {
			return !entry.retired && entry.grant.token == bound.grant.token && entry.unit == bound.unit &&
			       entry.unitId == bound.unitId && entry.peer == peers[k] && entry.peerPlayer == player;
		});
		if (live) session.Resolve(peers[k], bound.grant.token, bound.unitId, name, std::time(nullptr), presentation::Pinned);
	}
}

// A guest's first move names its native client and player: bind the peer whose request waits for that player.
void BindMover(const D2RL::PluginContext* context, const net::ClientCommandRequest* request) noexcept {
	if (!g_required || !request || request->structSize < net::ClientCommandRequestSize ||
	    request->player == D2RL::InvalidPlayerHandle || request->clientId == 0 || request->clientId == InvalidClient) return;

	std::array<Request, 16> pending;
	Game* game;
	uint16_t gameId;
	{
		std::lock_guard lock(g_lock);
		Expire();
		pending = g_requests;
		game = g_game;
		gameId = g_gameId;
	}
	if (!game) return;
	Request matched {};
	for (const auto& candidate : pending) {
		if (candidate.peer == net::InvalidPeerHandle) continue;
		if (candidate.player == request->player) {
			if (matched.peer != net::InvalidPeerHandle) return;
			matched = candidate;
		}
	}
	if (matched.peer == net::InvalidPeerHandle || d2r::HostGameById(gameId).game != game) return;

	Unit* player = nullptr;
	void* client = nullptr;
	const auto getUnit = d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit);
	auto* record = At<void*>(game, d2r::rva::GameClients);
	for (unsigned i = 0; record && i < 16; ++i, record = At<void*>(record, d2r::rva::ClientNext)) {
		if (At<uint32_t>(record, 0) == request->clientId) {
			client = record;
			player = getUnit(record, 0);
			break;
		}
	}
	if (!client || !player) return;

	const auto unit = At<uint32_t>(player, d2r::rva::UnitIdField);
	Ticket ticket {};
	HomeIdentity identity {};
	Digest digest {};
	{
		std::lock_guard lock(g_lock);
		if (g_game != game || matched.deadline < GetTickCount64()) return;
		for (auto& entry : g_admissions) {
			if (!entry.retired && entry.client == request->clientId && entry.unit == player && entry.unitId == unit) {
				if (entry.peer != net::InvalidPeerHandle && entry.peer != matched.peer) return;
				entry.peer = matched.peer;
				entry.channel = matched.channel;
				entry.peerPlayer = request->player;
				ticket = entry.grant.token;
				IdentityOf(entry, identity);
				digest = entry.grant.digest;
				break;
			}
		}
		if (ticket == Empty) return;
		bool took = false;
		for (auto& current : g_requests) {
			if (current.peer == matched.peer && current.serial == matched.serial) {
				current = {};
				took = true;
				break;
			}
		}
		if (!took) return;
	}
	constexpr size_t prefixSize = sizeof(TimeBindPrefix) - 1;
	TimeBinding binding {};
	if (matched.size == prefixSize + sizeof(binding.nonce) &&
	    std::memcmp(matched.text, TimeBindPrefix, prefixSize) == 0) {
		binding.identity = identity;
		binding.digest = digest;
		binding.unitId = unit;
		std::memcpy(binding.nonce, matched.text + prefixSize, sizeof(binding.nonce));
		if (g_network->sendToClient(context, matched.channel, matched.peer, TimeBindingMessage,
		                            &binding, sizeof(binding)) == net::Result::Success) {
			NotifyGuestTimeBinding(client, true);
		}
	} else {
		QueueBoundHostChat(context, request->clientId, unit, ticket, identity, matched.text, matched.size);
	}
	// Queued, never run here: getPeerPlayer answers Busy while a client command is being dispatched.
	if (presentation::link::Session().Waiting(matched.peer)) g_threads->runOnGameThread(context, ResolveOffers, nullptr);
}

auto OnNative(const D2RL::PluginContext* context, const net::ClientCommandRequest* request, void*) noexcept
    -> net::ClientCommandOutcome {
	BindMover(context, request);
	// PassThrough only forwards the result: without callNext the SDK drops the move (#3434).
	if (request) (void)request->callNext(request);
	return net::ClientCommandOutcome::PassThrough;
}

}  // namespace

void Start(const D2RL::PluginContext* context) noexcept {
	presentation::link::Start();  // guests too: they ask their companion for a presentation
	const bool knownImage = build_guard::ImageStamp(static_cast<uintptr_t>(context->exeBase)) == image_gate::GameStamp &&
	                        d2r::BoundCoreStamp().value_or(0) == image_gate::CacheCoreStamp;
	if (knownImage) BCryptOpenAlgorithmProvider(&g_sha, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
	try {
		const auto directory = resources::SidecarDirectory(context);
		if (directory.empty()) return;
		const auto path = directory / "pd2r-lan-host.txt";
		g_requested = std::filesystem::exists(path);
		if (!g_requested) return;
		std::ifstream config(path);
		if (!g_sha || !LanChatHostAvailable() || !SocketChatAvailable() || d2r::sig::ClientUnit.state != sigscan::State::Ok ||
		    d2r::sig::GameKey.state != sigscan::State::Ok || d2r::sig::GameById.state != sigscan::State::Ok ||
		    context->QueryService(&g_network) != D2RL::ServiceQueryResult::Success ||
		    !D2RL::HasNetworkServiceField(g_network, D2RL::NetworkServiceUnwrapClientCommandFieldEnd) ||
		    !g_network->getPeerPlayer || !g_network->wrapClientCommand ||
		    context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
		    !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize) || !g_threads->runOnGameThread) {
			plog::Warn("LAN identity: unsupported game, core, or SDK; relay unavailable");
			return;
		}
		std::string name;
		std::getline(config, name);
		constexpr std::string_view Prefix = "pd2r-lan-";
		if (!name.starts_with(Prefix) || name.size() <= Prefix.size() || name.size() > Prefix.size() + 48 ||
		    name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos ||
		    !GateHooks(context)) {
			plog::Warn("LAN identity: invalid host configuration or native hooks");
			return;
		}
		const net::ClientCommandWrapperRegistration walk {net::ClientCommandWrapperRegistrationSize, 0x01, OnNative, nullptr};
		const net::ClientCommandWrapperRegistration run {net::ClientCommandWrapperRegistrationSize, 0x03, OnNative, nullptr};
		net::ClientCommandWrapperHandle walkHandle {}, runHandle {};
		if (g_network->wrapClientCommand(context, &walk, &walkHandle) != net::Result::Success ||
		    g_network->wrapClientCommand(context, &run, &runHandle) != net::Result::Success) {
			plog::Warn("LAN identity: command wrapper unavailable");
			return;
		}
		g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
		g_pipe = OpenPipe(name);
		if (!g_stop || g_pipe == INVALID_HANDLE_VALUE) {
			plog::Warn("LAN identity: could not create the protected grant pipe");
			return;
		}
		g_worker = new std::thread(Serve);
		g_required = true;
		plog::Info("LAN identity: authenticated admission is on");
	} catch (...) {
		plog::Warn("LAN identity: could not initialize authenticated admission");
	}
}

void Stop() noexcept {
	presentation::link::Stop();
	g_required = false;
	g_requested = false;
	if (g_stop) SetEvent(g_stop);
	if (g_worker) {
		g_worker->join();
		delete g_worker;
		g_worker = nullptr;
	}
	if (g_pipe != INVALID_HANDLE_VALUE) CloseHandle(g_pipe);
	if (g_stop) CloseHandle(g_stop);
	if (g_sha) BCryptCloseAlgorithmProvider(g_sha, 0);
	g_pipe = INVALID_HANDLE_VALUE;
	g_stop = nullptr;
	g_sha = nullptr;
	GameLeft();
}

void GameLeft() noexcept {
	char token[presentation::MaxToken + 1] {};
	bool hosted;
	{
		std::lock_guard lock(g_lock);
		hosted = presentation::link::Session().End(token);
		g_game = nullptr;
		g_progressHost = nullptr;
		g_progressHostIdentity = {};
		std::memset(g_hostName, 0, sizeof(g_hostName));
		g_hostUnit = 0;
		g_progressSession = {};
		g_hadGuest = false;
		++g_epoch;
		g_provider = nullptr;
		g_providerAmbiguous = false;
		g_admissions = {};
		g_requests = {};
	}
	if (hosted) presentation::link::CloseGame(token);
}

auto Snapshot(void* client, Digest& digest, persistence::ProgressMode& mode) noexcept -> bool {
	if (!client || At<uint64_t>(client, 0x288) == 0) return false;
	const auto* entry = At<void*>(client, 0x280);
	if (!entry) return false;
	auto* data = At<uint8_t*>(entry, 0);
	const uint32_t size = At<uint32_t>(entry, 8);
	if (!data || size < 16 || size > 4 * 1024 * 1024) return false;
	mode = persistence::ModeFromSave({data, size});
	return g_sha &&
	       BCryptHash(g_sha, nullptr, 0, data, size, digest.data(), static_cast<ULONG>(digest.size())) == 0;
}

auto BeforeSave(Game* game, void* client, const Digest* digest, Ticket& ticket) noexcept -> bool {
	if (!g_requested) return true;
	if (!game || !client) return false;
	const auto id = At<uint32_t>(client, 0);
	if (id == 0) {
		GameLeft();
		return true;
	}
	std::lock_guard lock(g_lock);
	if (!g_required || game != g_game || g_providerAmbiguous || !digest) return false;
	Expire();
	for (auto& entry : g_admissions) {
		if (entry.client != id || entry.consumed || entry.retired) continue;
		entry.consumed = true;
		if (entry.grant.digest != *digest) {
			entry = {};
			return false;
		}
		ticket = entry.grant.token;
		return true;
	}
	return false;
}

auto AfterSave(Game* game, void* client, Unit* player, const Ticket& ticket, HomeIdentity& identity) noexcept -> bool {
	if (!g_required) return false;
	std::lock_guard lock(g_lock);
	if (At<uint32_t>(client, 0) == 0) {
		if (player && g_game != game) {
			g_game = game;
			g_gameId = At<uint16_t>(game, d2r::rva::GameIdField);
			std::memcpy(g_hostName, static_cast<const char*>(client) + d2r::rva::ClientName, sizeof(g_hostName) - 1);
			g_hostUnit = At<uint32_t>(player, d2r::rva::UnitIdField);
			presentation::link::Session().Begin(g_epoch);
			presentation::link::OpenGame(g_epoch);  // only queues: the companion answers on its own thread
		}
		return false;
	}
	if (g_game != game || ticket == Empty) return false;
	for (auto& entry : g_admissions) {
		if (entry.grant.token != ticket || entry.client != At<uint32_t>(client, 0)) continue;
		if (!player || At<uint32_t>(player, 0) != 0) {
			entry = {};
			return false;
		}
		entry.unit = player;
		entry.unitId = At<uint32_t>(player, d2r::rva::UnitIdField);
		if (entry.retired) {
			entry = {};
			return false;
		}
		IdentityOf(entry, identity);
		g_hadGuest = true;
		return true;
	}
	return false;
}

auto ProgressAvailable() noexcept -> bool { return g_required; }

void RememberProgressHost(Game* game, Unit* player, const HomeIdentity& identity) noexcept {
	if (!g_required) return;
	persistence::ProgressSession session {};
	if (BCryptGenRandom(nullptr, session.data(), static_cast<ULONG>(session.size()),
	                    BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return;
	std::lock_guard lock(g_lock);
	if (g_game != game) return;
	g_progressHost = player;
	g_progressHostIdentity = identity;
	g_progressSession = session;
}

auto ResolveProgressActor(Game* game, uint32_t unitId, persistence::LanWrite& write) noexcept -> bool {
	if (!g_required || !game) return false;
	std::lock_guard lock(g_lock);
	if (g_game != game || !g_hadGuest || g_providerAmbiguous || g_progressSession == persistence::ProgressSession{}) {
		return false;
	}
	const auto getUnit = d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit);
	auto* client = At<void*>(game, d2r::rva::GameClients);
	for (unsigned i = 0; client && i < 16; ++i, client = At<void*>(client, d2r::rva::ClientNext)) {
		auto* player = getUnit(client, 0);
		if (!player || At<uint32_t>(player, 0) != 0 || At<uint32_t>(player, d2r::rva::UnitIdField) != unitId) continue;
		const auto id = At<uint32_t>(client, 0);
		write.session = g_progressSession;
		write.guest = id != 0;
		if (id == 0) {
			if (player != g_progressHost || !g_progressHostIdentity.account[0]) return false;
			write.identity = g_progressHostIdentity;
			return true;
		}
		for (const auto& entry : g_admissions) {
			if (!entry.retired && entry.client == id && entry.unit == player && entry.unitId == unitId &&
			    entry.provider == g_provider) {
				IdentityOf(entry, write.identity);
				return true;
			}
		}
	}
	return false;
}

auto TicketActive(const Ticket& ticket) noexcept -> bool {
	if (ticket == Empty) return false;
	uint16_t port = 0;
	DWORD pid = 0;
	{
		std::lock_guard lock(g_lock);
		for (const auto& entry : g_admissions) {
			if (entry.grant.token == ticket && entry.unit && !entry.retired) {
				port = entry.grant.port;
				pid = entry.relayPid;
				break;
			}
		}
	}
	if (!port || NativeOwner(port) != pid) return false;
	std::lock_guard lock(g_lock);
	return std::any_of(g_admissions.begin(), g_admissions.end(), [&](const Admission& entry) {
		return entry.grant.token == ticket && entry.unit && !entry.retired;
	});
}

// Cosmetic display only. A guest's profile remains on that guest, as for /accountstats.
auto IsCosmeticDisplay(const char* text, uint32_t size) noexcept -> bool {
	return (size == sizeof("aura-display 0") || size == sizeof("aura-display 0 0 0") ||
	        playtime::CosmeticChoices::DisplayedFootsteps(text, size) > 0 ||
	        (size == sizeof(playtime::CosmeticChoices::Message) && playtime::CosmeticChoices::DisplayedBack(text, size) > 0)) &&
	       std::strncmp(text, "aura-display ", 13) == 0;
}

// The caller holds g_lock while using the entry. A recycled unit pointer alone cannot identify a guest.
static auto BoundGuest(Game* game, Unit* unit, uint32_t clientId) noexcept -> const Admission* {
	if (!game || !unit || !clientId || !g_required || g_game != game || g_providerAmbiguous) return nullptr;
	for (const auto& entry : g_admissions)
		if (!entry.retired && entry.client == clientId && entry.provider == g_provider && entry.unit == unit &&
		    entry.unitId == At<uint32_t>(unit, d2r::rva::UnitIdField))
			return &entry;
	return nullptr;
}

auto GuestPortal(Game* game, Unit* unit, uint32_t clientId) noexcept -> int {
	std::lock_guard lock(g_lock);
	const auto* entry = BoundGuest(game, unit, clientId);
	if (!entry) return -1;
	return presentation::link::Session().Portal(entry->grant.token, entry->unitId, entry->portal, std::time(nullptr));
}

void SetGuestPortal(const Ticket& ticket, int choice) noexcept {
	std::lock_guard lock(g_lock);
	for (auto& entry : g_admissions) {
		if (entry.retired || entry.grant.token != ticket) continue;
		entry.portal = choice;
		return;
	}
}

// Read every sample, so a lapsed presentation turns the look off and a refreshed one on without another display.
auto GuestAura(Game* game, Unit* unit, uint32_t clientId, bool& genesis, bool& angelic, bool& wings) noexcept -> int {
	std::lock_guard lock(g_lock);
	const auto* entry = BoundGuest(game, unit, clientId);
	if (!entry) return -1;
	const int64_t now = std::time(nullptr);
	auto& session = presentation::link::Session();
	const bool shown = session.Shows(entry->grant.token, entry->footsteps, now);
	genesis = shown && entry->footsteps == persistence::FootstepsChoice::Genesis;
	angelic = shown && entry->footsteps == persistence::FootstepsChoice::Angelic;
	wings = session.Wings(entry->grant.token, entry->unitId, entry->back, now);
	return entry->aura;
}

void SetGuestAura(const Ticket& ticket, int choice, int footsteps, int back) noexcept {
	std::lock_guard lock(g_lock);
	for (auto& entry : g_admissions)
		if (!entry.retired && entry.grant.token == ticket) {
			entry.aura = choice;
			entry.footsteps = footsteps;
			entry.back = back;
		}
}

auto OpenPresentation(uint64_t epoch, std::string_view game, int64_t expires) noexcept -> bool {
	std::lock_guard lock(g_lock);
	return g_required && g_game && epoch == g_epoch && presentation::link::Session().Opened(epoch, game, expires, std::time(nullptr));
}

void HostName(char (&out)[16]) noexcept {
	std::lock_guard lock(g_lock);
	std::memcpy(out, g_hostName, sizeof(out));
}

void PresentHost(std::string_view text) noexcept {
	std::lock_guard lock(g_lock);
	if (g_required && g_game) presentation::link::Session().Own(g_hostUnit, g_hostName, text, std::time(nullptr), presentation::Pinned);
}

void OfferPresentation(const D2RL::PluginContext* context, uint64_t, uint64_t peer, const char* text, uint32_t size) noexcept {
	if (!g_required || peer == net::InvalidPeerHandle || !text) return;
	{
		std::lock_guard lock(g_lock);
		if (!g_game || !presentation::link::Session().Offer(peer, {text, size}, GetTickCount64())) return;
	}
	g_threads->runOnGameThread(context, ResolveOffers, nullptr);
}

auto StillBound(Game* game, void* client, Unit* player, const Ticket& ticket) noexcept -> bool {
	if (!client || !player || ticket == Empty) return false;
	std::lock_guard lock(g_lock);
	if (g_game != game) return false;
	for (const auto& entry : g_admissions) {
		if (entry.grant.token == ticket && entry.client == At<uint32_t>(client, 0) && entry.unit == player &&
		    entry.unitId == At<uint32_t>(player, d2r::rva::UnitIdField)) return true;
	}
	return false;
}

void RequestChat(const D2RL::PluginContext* context, uint64_t channel, uint64_t peer,
                 const char* text, uint32_t size) noexcept {
	if (!g_required || peer == net::InvalidPeerHandle || !text || !size || size > MaxText || text[size - 1] != '\0') return;
	uint64_t serial;
	{
		std::lock_guard lock(g_lock);
		if (!g_game) return;
		Expire();
		const bool display = IsDisplay(text, size);
		Request* slot = nullptr;
		for (auto& request : g_requests) {
			if (request.peer == peer) {
				// A guest repeats its binding request until it moves: that never replaces a command waiting for the same move.
				if (IsBindRequest(text) && !IsBindRequest(request.text)) return;
				// Nor does a display, which the guest's client also sends by itself: it takes a slot of its own until ResolvePeer.
				// It does replace a binding request, which the guest sends again.
				const bool waits = !IsDisplay(request.text, request.size) && !IsBindRequest(request.text);
				if (display && waits) continue;
				slot = &request;
				if (display || waits) break;
			} else if (!slot && request.peer == net::InvalidPeerHandle) {
				slot = &request;
			}
		}
		if (!slot) return;
		serial = ++g_nextRequest;
		*slot = {channel, peer, GetTickCount64() + Lifetime, serial, D2RL::InvalidPlayerHandle, size, {}};
		std::memcpy(slot->text, text, size);
	}
	if (g_threads->runOnGameThread(context, ResolvePeer, reinterpret_cast<void*>(static_cast<uintptr_t>(serial))) !=
	    D2RL::Threads::Result::Success) {
		std::lock_guard lock(g_lock);
		for (auto& request : g_requests) {
			if (request.serial == serial) request = {};
		}
	}
}

void PeerLeft(uint64_t peer) noexcept {
	if (peer == net::InvalidPeerHandle) return;
	std::lock_guard lock(g_lock);
	for (auto& entry : g_admissions) {
		if (entry.peer == peer) Retire(entry);
	}
	for (auto& entry : g_requests) {
		if (entry.peer == peer) entry = {};
	}
	presentation::link::Session().PeerLeft(peer);
}

}  // namespace pd2::lan
