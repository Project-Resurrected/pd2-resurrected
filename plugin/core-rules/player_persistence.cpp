#include "player_persistence.h"

#include "alpha/alpha_session.h"
#include "alpha/challenge_facts.h"
#include "log.h"
#include "lan_identity.h"
#include "mod_resources.h"
#include "set_home.h"

#include <D2RLPlugin/api.h>

#include <windows.h>
#include <knownfolders.h>
#include <shlobj.h>
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <mutex>
#include <thread>

namespace pd2::persistence {
namespace {

constexpr size_t MaxWrites = 16;
constexpr size_t MaxProgress = 1024;
constexpr size_t ProgressBatch = 64;
std::filesystem::path g_saveDir;
std::filesystem::path g_database;
std::unique_ptr<PlayerStore> g_writer;
HomeWriteComplete g_complete = nullptr;
// Loader unload joins this thread. Process termination can bypass plugin unload.
std::thread* g_worker = nullptr;
std::mutex g_lock;
std::condition_variable g_ready;
HomeWrite g_writes[MaxWrites];
size_t g_start = 0;
size_t g_count = 0;
LanWrite g_progress[MaxProgress];
// Group length at its first ring slot. A kill and its category counters commit together.
size_t g_groupSize[MaxProgress];
size_t g_progressStart = 0;
size_t g_progressCount = 0;
bool g_progressOverflow = false;
bool g_stopping = false;
bool g_checkpoint = false;
// Alpha League session hint (#3472): latest state only. Empty path = off (Standard, no opt-in or bad opt-in).
std::filesystem::path g_hintPath;
char g_run[alpha::RunLength + 1] = {};
alpha::Hint g_hint;
// Season Challenges (#3507), Alpha opt-in as the hint: facts earned since the last write per mode (soft, hard) under
// g_lock, and the writer thread's own totals, which only grow.
alpha::Facts g_earned[2];
alpha::FactsDoc g_held[2];
// The Season Challenges panel (#3495), under g_lock: each mode's file as this process found it, and every fact earned
// since, so the panel's total never depends on when the writer last ran.
alpha::FactsDoc g_base[2];
alpha::Facts g_session[2];
uint64_t g_factsVersion = 0;

auto SaveDirectory(const D2RL::PluginContext* context, bool* alphaProfile) -> std::filesystem::path {
	std::string json;
	char savepath[260];
	if (!resources::Read(context, "modinfo.json", &json, 8190) ||
	    !sethome::SavePath(json.c_str(), savepath, sizeof(savepath))) {
		return {};
	}
	*alphaProfile = alpha::Profile(savepath);
	const std::filesystem::path profile = savepath;
	if (profile.has_root_path()) {
		return {};
	}
	for (const auto& part : profile) {
		if (part == ".." || part == ".") {
			return {};
		}
	}
	PWSTR raw = nullptr;
	const auto result = SHGetKnownFolderPath(FOLDERID_SavedGames, 0, nullptr, &raw);
	const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> saved(raw, CoTaskMemFree);
	if (FAILED(result) || !saved) {
		return {};
	}
	const auto base = std::filesystem::path(saved.get()) / "Diablo II Resurrected";
	return profile.empty() ? base : base / "mods" / profile;
}

auto Backup() noexcept -> bool {
	try {
		if (BackupPlayerStore(g_database)) {
			return true;
		}
	} catch (...) {
	}
	plog::Warn("player persistence: could not update the SQLite backup");
	return false;
}

// Atomic replace: a reader sees the old document or the new one, never a partial one.
auto WriteAtomic(const std::filesystem::path& path, const char* text, size_t size) noexcept -> bool {
	bool ok = false;
	try {
		auto temp = path;
		temp += L".tmp";
		const HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (file != INVALID_HANDLE_VALUE) {
			DWORD written = 0;
			ok = size != 0 && WriteFile(file, text, static_cast<DWORD>(size), &written, nullptr) && written == size &&
			     FlushFileBuffers(file);
			CloseHandle(file);
			ok = ok && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
			if (!ok) DeleteFileW(temp.c_str());
		}
	} catch (...) {
		ok = false;
	}
	return ok;
}

void PublishHint(uint64_t generation, bool inGame) noexcept {
	static bool warned = false;
	char text[160];
	const size_t size = alpha::Format(text, sizeof(text), g_run, GetCurrentProcessId(), generation, inGame);
	const bool ok = WriteAtomic(g_hintPath, text, size);
	if (!ok && !warned) {
		plog::Warn("Alpha session hint: could not publish pd2r-session.json");
		warned = true;
	}
}

// The file's text, at most one byte over the facts cap so an oversized file is refused; empty when missing, nothing
// when it exists but cannot be read (held by another process), so it is never mistaken for a missing file.
auto ReadSmall(const std::filesystem::path& path) -> std::optional<std::string> {
	const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
	                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		const auto error = GetLastError();
		return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? std::optional<std::string>(std::string {}) : std::nullopt;
	}
	std::string text(alpha::FactsCap + 1, '\0');
	DWORD read = 0;
	const bool ok = ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &read, nullptr) != FALSE;
	CloseHandle(file);
	if (!ok) return std::nullopt;
	text.resize(read);
	return text;
}

// Season Challenges (#3507): merge the earned facts into each mode's file while the confirmed track is open. The file
// takes the larger of what this process holds and what the file says, so a restart, a crash or a deleted file never
// lowers a count. Facts earned while no season is open are dropped; facts a file we could not read kept out of the
// totals go back for the next write.
void WriteChallengeFacts() noexcept {
	static bool warned = false;
	alpha::Facts earned[2];
	{
		std::lock_guard lock(g_lock);
		std::swap(earned, g_earned);
	}
	bool ok = true;
	try {
		const auto track = ReadSmall(g_saveDir / alpha::TrackFile);
		const auto season = track ? alpha::OpenSeason(*track) : std::string {};
		ok = track.has_value();
		if (ok && season.empty()) {
			for (auto& facts : earned) facts.clear();
		}
		for (int hardcore = 0; hardcore < 2 && !season.empty(); ++hardcore) {
			auto& held = g_held[hardcore];
			if (earned[hardcore].empty() && held.season != season) continue;
			if (held.season != season) held = {season, hardcore ? "hardcore" : "softcore", {}};
			const auto path = g_saveDir / alpha::FactsFile(hardcore);
			alpha::FactsDoc file;
			const auto read = ReadSmall(path);
			if (!read) {
				// Not into `held`: Grow would later take the file's larger total instead of adding them to it.
				ok = false;
				continue;
			}
			const auto& text = *read;
			if (!text.empty() && alpha::ReadFacts(text, file) && file.mode == held.mode) {
				if (file.season == season) {
					alpha::Grow(held.facts, file.facts);
				} else {
					auto old = path;
					old.replace_extension(std::filesystem::path(file.season + ".txt"));
					MoveFileExW(path.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
				}
			} else if (!text.empty()) {
				// Malformed, or another mode's header: keep it beside the file, never fold it in.
				auto bad = path;
				bad += L".bad";
				MoveFileExW(path.c_str(), bad.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
			}
			alpha::MoveEarned(earned[hardcore], held.facts);
			const auto out = alpha::WriteFacts(held);
			ok = WriteAtomic(path, out.data(), out.size()) && ok;
		}
	} catch (...) {
		ok = false;
	}
	try {
		std::lock_guard lock(g_lock);
		for (int hardcore = 0; hardcore < 2; ++hardcore) alpha::MoveEarned(earned[hardcore], g_earned[hardcore]);
	} catch (...) {
	}
	if (!ok && !warned) {
		plog::Warn("Season Challenges: could not write the facts file");
		warned = true;
	}
}

void StartHint(bool alphaProfile) noexcept {
	char run[64] = {};
	size_t length = 0;
	if (getenv_s(&length, run, sizeof(run), "PD2R_ALPHA_RUN") != 0 || length == 0) {
		if (length > sizeof(run)) plog::Warn("Alpha session hint off: PD2R_ALPHA_RUN is malformed");
		return;  // opt-out: no env, no file
	}
	if (!alpha::ValidRun(run)) {
		plog::Warn("Alpha session hint off: PD2R_ALPHA_RUN is malformed");
		return;
	}
	if (!alphaProfile) {
		plog::Warn("Alpha session hint off: PD2R_ALPHA_RUN is set but this is not the Alpha profile");
		return;
	}
	std::memcpy(g_run, run, sizeof(g_run));
	g_hintPath = g_saveDir / alpha::HintFile;
	plog::Info("Alpha session hint on");
	for (int hardcore = 0; hardcore < 2; ++hardcore) {
		try {
			alpha::FactsDoc doc;
			const auto text = ReadSmall(g_saveDir / alpha::FactsFile(hardcore));
			if (text && alpha::ReadFacts(*text, doc) && doc.mode == (hardcore ? "hardcore" : "softcore")) g_base[hardcore] = doc;
		} catch (...) {
		}
	}
}

void RunWriter() noexcept {
	bool changed = false;
	bool warned = false;
	for (;;) {
		HomeWrite write {};
		bool haveWrite = false;
		bool overflow = false;
		std::array<LanWrite, ProgressBatch> batch;
		size_t batchCount = 0;
		bool stopping = false;
		{
			std::unique_lock lock(g_lock);
			g_ready.wait(lock, [] { return g_count || g_progressCount || g_stopping || g_checkpoint || g_hint.pending; });
			overflow = g_progressOverflow;
			g_progressOverflow = false;
			haveWrite = g_count != 0;
			if (haveWrite) {
				write = g_writes[g_start];
				g_start = (g_start + 1) % MaxWrites;
				--g_count;
			} else if (g_progressCount) {
				while (g_progressCount && g_groupSize[g_progressStart] <= batch.size() - batchCount) {
					const size_t group = g_groupSize[g_progressStart];
					for (size_t i = 0; i < group; ++i) {
						batch[batchCount++] = g_progress[g_progressStart];
						g_progressStart = (g_progressStart + 1) % MaxProgress;
					}
					g_progressCount -= group;
				}
			} else {
				stopping = g_stopping;
				g_checkpoint = false;
			}
		}
		bool publish = false;
		uint64_t hintGeneration = 0;
		bool hintInGame = false;
		bool earned = false;
		if (!haveWrite && !batchCount) {
			std::lock_guard lock(g_lock);
			publish = g_hint.Take(&hintGeneration, &hintInGame);
			earned = !g_earned[0].empty() || !g_earned[1].empty();
		}
		if (overflow && !warned) {
			plog::Warn("LAN progress: writer queue full; some events were lost");
			warned = true;
		}
		if (haveWrite) {
			const auto authorize = [](const void* request) noexcept -> bool {
				const auto& work = *static_cast<const HomeWrite*>(request);
				return work.clientId == 0 || lan::TicketActive(work.ticket);
			};
			const bool committed = write.portal >= 0
			    ? write.clientId == 0 && g_writer->WritePortal(write.identity.View(), write.portal)
			    : write.aura >= 0
			    ? write.clientId == 0 && g_writer->WriteAura(write.identity.View(), write.aura)
			    : write.footsteps >= 0
			    ? write.clientId == 0 && g_writer->WriteFootsteps(write.identity.View(), write.footsteps)
			    : write.back >= 0
			    ? write.clientId == 0 && g_writer->WriteBack(write.identity.View(), write.back)
			    : g_writer->WriteHome(write.identity.View(), write.act, authorize, &write);
			changed |= committed;
			g_complete(write, committed);
		} else if (batchCount) {
			std::array<LanEvent, ProgressBatch> events;
			for (size_t i = 0; i < batchCount; ++i) {
				const auto& entry = batch[i];
				events[i] = {entry.identity.View(), entry.session, entry.counter, entry.eventId, entry.amount, entry.guest, entry.createdUnixSeconds, entry.mode};
			}
			const auto work = std::span(events.data(), batchCount);
			const auto result = CommitProgressBatch(*g_writer, work, [] {
				std::lock_guard lock(g_lock);
				return g_stopping;
			}, [] { std::this_thread::sleep_for(std::chrono::milliseconds(50)); });
			if (result == LanWriteResult::Committed) {
				changed = true;
			} else if (!warned) {
				plog::Warn("LAN progress: SQLite could not commit a batch");
				warned = true;
			}
		} else {
			changed = changed && !Backup();
			// After the writes queued before it and the backup, so "left" follows this session's SQLite data.
			// Before "left". Recreate Game sends no "left": the new game's "in-game" writes what the old one earned (#4147).
			if ((publish && (!hintInGame || earned)) || (stopping && !g_hintPath.empty())) WriteChallengeFacts();
			if (publish) PublishHint(hintGeneration, hintInGame);
			if (stopping) {
				break;
			}
		}
	}
	g_writer.reset();
}

}  // namespace

auto StartPlayerPersistence(const D2RL::PluginContext* context, HomeWriteComplete complete) noexcept -> bool {
	try {
		bool alphaProfile = false;
		g_saveDir = SaveDirectory(context, &alphaProfile);
		if (g_saveDir.empty()) {
			plog::Warn("player persistence: could not resolve the mod's save directory");
			return false;
		}
		std::filesystem::create_directories(g_saveDir);
		g_database = g_saveDir / "pd2r-player.sqlite3";
		g_writer = OpenPlayerStore(g_database);
		if (g_writer) {
			StartHint(alphaProfile);
			g_stopping = false;
			g_complete = complete;
			g_worker = new std::thread(RunWriter);
			return true;
		}
	} catch (...) {
		g_writer.reset();
	}
	plog::Warn("player persistence: could not open the profile database; see docs/player-persistence.md");
	return false;
}

void CheckpointPlayerPersistence() noexcept {
	{
		std::lock_guard lock(g_lock);
		if (g_stopping || g_worker == nullptr) {
			return;
		}
		g_checkpoint = true;
	}
	g_ready.notify_one();
}

void QueueSessionHint(bool inGame) noexcept {
	{
		std::lock_guard lock(g_lock);
		if (g_hintPath.empty() || g_stopping || g_worker == nullptr) {
			return;
		}
		g_hint.Queue(inGame);
	}
	g_ready.notify_one();
}

auto ChallengeFactsOn() noexcept -> bool {
	std::lock_guard lock(g_lock);
	return !g_hintPath.empty() && !g_stopping && g_worker != nullptr;
}

auto ReadConfirmedTrack() noexcept -> std::optional<std::string> {
	if (!ChallengeFactsOn()) return std::nullopt;
	try {
		return ReadSmall(g_saveDir / alpha::TrackFile);
	} catch (...) {
		return std::nullopt;
	}
}

void RecordChallengeFact(ProgressMode mode, const char* key, uint64_t value) noexcept {
	if (mode == ProgressMode::Unknown || !key) return;
	std::lock_guard lock(g_lock);
	if (g_hintPath.empty() || g_stopping || g_worker == nullptr) return;
	try {
		alpha::Earn(g_earned[mode == ProgressMode::Hardcore], key, value);
		// Every kill records the character's level again: a level that did not rise is nothing new to ChallengeTotals
		if (alpha::Earn(g_session[mode == ProgressMode::Hardcore], key, value)) ++g_factsVersion;
	} catch (...) {
	}
}

auto ChallengeFolder() noexcept -> std::filesystem::path {
	std::lock_guard lock(g_lock);
	try {
		return g_hintPath.empty() ? std::filesystem::path {} : g_saveDir;
	} catch (...) {
		return {};
	}
}

auto ChallengeTotals(std::string_view season, alpha::Facts& merged, uint64_t known) noexcept -> uint64_t {
	std::lock_guard lock(g_lock);
	if (g_hintPath.empty()) return 0;
	if (known == g_factsVersion + 1) return known;  // nothing new: no copy
	try {
		alpha::Facts mode[2];
		for (int hardcore = 0; hardcore < 2; ++hardcore) {
			if (g_base[hardcore].season == season) mode[hardcore] = g_base[hardcore].facts;
			for (const auto& [key, value] : g_session[hardcore]) alpha::Earn(mode[hardcore], key, value);
		}
		merged = alpha::MergeModes(mode[0], mode[1]);
	} catch (...) {
		return 0;
	}
	return g_factsVersion + 1;
}

void StopPlayerPersistence() noexcept {
	{
		std::lock_guard lock(g_lock);
		g_stopping = true;
	}
	g_ready.notify_one();
	if (g_worker != nullptr) {
		g_worker->join();
		delete g_worker;
		g_worker = nullptr;
	}
}

auto ReadSaveMode(const char* name) noexcept -> ProgressMode {
	if (g_saveDir.empty() || !sethome::SafeName(name)) return ProgressMode::Unknown;
	try {
		const auto path = g_saveDir / sethome::NamePath(std::string(name) + ".d2s");
		// Shared for deletion too, so the game can replace the file at any time.
		const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (file == INVALID_HANDLE_VALUE) return ProgressMode::Unknown;
		uint8_t head[0x15];
		DWORD size = 0;
		const bool read = ReadFile(file, head, sizeof(head), &size, nullptr) != FALSE;
		CloseHandle(file);
		return read ? ModeFromSave({head, size}) : ProgressMode::Unknown;
	} catch (...) {
		return ProgressMode::Unknown;
	}
}

auto ResolveHomeIdentity(const char* name, const std::array<uint8_t, 32>* digest, HomeIdentity& identity,
                         int64_t* fileCreatedUnixSeconds, ProgressMode* mode) noexcept -> bool {
	if (g_saveDir.empty() || !sethome::SafeName(name)) {
		return false;
	}
	try {
		const auto path = g_saveDir / sethome::NamePath(std::string(name) + ".d2s");
		const HANDLE file = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
		                                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
		                                FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
		if (file == INVALID_HANDLE_VALUE) {
			return false;
		}
		const std::unique_ptr<void, decltype(&CloseHandle)> fileHandle(file, CloseHandle);
		FILE_ID_INFO id {};
		FILE_BASIC_INFO info {};
		const bool read = GetFileInformationByHandleEx(file, FileIdInfo, &id, sizeof(id)) != FALSE &&
		                  GetFileInformationByHandleEx(file, FileBasicInfo, &info, sizeof(info)) != FALSE;
		if (!read || (info.FileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) != 0 ||
		    info.CreationTime.QuadPart <= 0) {
			return false;
		}
		char fileKey[80];
		int offset = std::snprintf(fileKey, sizeof(fileKey), "%016llx:%016llx:",
		                           id.VolumeSerialNumber, static_cast<unsigned long long>(info.CreationTime.QuadPart));
		for (const auto byte : id.FileId.Identifier) {
			std::snprintf(fileKey + offset, 3, "%02x", static_cast<unsigned>(byte));
			offset += 2;
		}
		if (fileCreatedUnixSeconds) {
			constexpr int64_t WindowsEpoch = 116444736000000000;
			*fileCreatedUnixSeconds = info.CreationTime.QuadPart > WindowsEpoch
			    ? (info.CreationTime.QuadPart - WindowsEpoch) / 10000000 : 0;
		}
		auto store = ReadPlayerStore(g_database);
		if (!store) return false;
		const auto managed = store->ResolveIdentity(name, fileKey, digest, identity.account, identity.key, mode);
		if (managed != ManagedIdentity::Unmanaged) return managed == ManagedIdentity::Verified;
		std::memcpy(identity.key, fileKey, static_cast<size_t>(offset) + 1);
		return true;
	} catch (...) {
		return false;
	}
}

auto ReadHome(const HomeIdentity& identity) noexcept -> int {
	if (g_database.empty()) {
		return 0;
	}
	try {
		auto reader = ReadPlayerStore(g_database);
		return reader ? reader->ReadHome(identity.View()).value_or(0) : 0;
	} catch (...) {
		return 0;
	}
}

auto QueueLanWrite(const LanWrite& write, bool finalTime) noexcept -> bool {
	return QueueLanWrites({&write, 1}, finalTime);
}

auto QueueLanWrites(std::span<const LanWrite> writes, bool finalTime) noexcept -> bool {
	if (writes.empty() || writes.size() > ProgressBatch) return false;
	{
		std::lock_guard lock(g_lock);
		if (g_stopping || !g_worker) return false;
		constexpr size_t FinalTimeSlots = 16;
		const size_t limit = finalTime ? MaxProgress : MaxProgress - FinalTimeSlots;
		if (g_progressCount + writes.size() > limit) {
			g_progressOverflow = true;
			return false;
		}
		g_groupSize[(g_progressStart + g_progressCount) % MaxProgress] = writes.size();
		for (const auto& write : writes) {
			g_progress[(g_progressStart + g_progressCount) % MaxProgress] = write;
			++g_progressCount;
		}
	}
	g_ready.notify_one();
	return true;
}

auto ReadPortal(CharacterKey key) noexcept -> std::optional<PortalChoice> {
	if (g_database.empty()) return std::nullopt;
	try {
		auto reader = ReadPlayerStore(g_database);
		return reader ? reader->ReadPortal(key) : std::nullopt;
	} catch (...) {
		return std::nullopt;
	}
}

auto ReadAura(CharacterKey key) noexcept -> std::optional<AuraChoice> {
	if (g_database.empty()) return std::nullopt;
	try {
		auto reader = ReadPlayerStore(g_database);
		return reader ? reader->ReadAura(key) : std::nullopt;
	} catch (...) {
		return std::nullopt;
	}
}

auto ReadFootsteps(CharacterKey key) noexcept -> std::optional<FootstepsChoice> {
	if (g_database.empty()) return std::nullopt;
	try {
		auto reader = ReadPlayerStore(g_database);
		return reader ? reader->ReadFootsteps(key) : std::nullopt;
	} catch (...) {
		return std::nullopt;
	}
}

auto ReadBack(CharacterKey key) noexcept -> std::optional<BackChoice> {
	if (g_database.empty()) return std::nullopt;
	try {
		auto reader = ReadPlayerStore(g_database);
		return reader ? reader->ReadBack(key) : std::nullopt;
	} catch (...) {
		return std::nullopt;
	}
}

auto ReadCombatTotals(CharacterKey key) noexcept -> std::optional<CombatTotals> {
	if (g_database.empty()) return std::nullopt;
	try {
		auto reader = ReadPlayerStore(g_database);
		return reader ? reader->ReadCombatTotals(key) : std::nullopt;
	} catch (...) {
		return std::nullopt;
	}
}

auto ReadAccountTotals(ProgressMode mode, const ProgressSession& session) noexcept -> std::optional<AccountTotals> {
	try {
		auto store = ReadPlayerStore(g_database);
		return store ? store->ReadAccountTotals(mode, session) : std::nullopt;
	} catch (...) {
		return std::nullopt;
	}
}

auto ReadLanTotal(CharacterKey key, LanCounter counter) noexcept -> std::optional<int64_t> {
	if (g_database.empty()) return std::nullopt;
	try {
		auto reader = ReadPlayerStore(g_database);
		return reader ? reader->ReadLanTotal(key, counter) : std::nullopt;
	} catch (...) {
		return std::nullopt;
	}
}

auto ReadTimes(CharacterKey key, const ProgressSession& session) noexcept -> std::optional<StoredTimes> {
	if (g_database.empty()) return std::nullopt;
	try {
		auto reader = ReadPlayerStore(g_database);
		return reader ? reader->ReadTimes(key, session) : std::nullopt;
	} catch (...) {
		return std::nullopt;
	}
}

auto QueueHomeWrite(const HomeWrite& write) noexcept -> bool {
	{
		std::lock_guard lock(g_lock);
		if (g_stopping || g_worker == nullptr || g_count == MaxWrites) {
			return false;
		}
		g_writes[(g_start + g_count) % MaxWrites] = write;
		++g_count;
	}
	g_ready.notify_one();
	return true;
}

}  // namespace pd2::persistence
