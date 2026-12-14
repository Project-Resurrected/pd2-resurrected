#include "player_persistence.h"

#include "log.h"
#include "lan_identity.h"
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
#include <cstring>
#include <fstream>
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

auto SaveDirectory(const D2RL::PluginContext* context) -> std::filesystem::path {
	if (context->modDirectory == nullptr || context->activeMod == nullptr || context->activeMod[0] == '\0') {
		return {};
	}
	const std::filesystem::path mod = context->modDirectory;
	std::ifstream info(mod / "modinfo.json", std::ios::binary);
	if (!info) {
		info.open(mod / (std::string(context->activeMod) + ".mpq") / "modinfo.json", std::ios::binary);
	}
	if (!info) {
		return {};
	}
	char json[8192] {};
	info.read(json, sizeof(json) - 1);
	char savepath[260];
	if (info.bad() || !info.eof() || !sethome::SavePath(json, savepath, sizeof(savepath))) {
		return {};
	}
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
			g_ready.wait(lock, [] { return g_count || g_progressCount || g_stopping || g_checkpoint; });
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
		if (overflow && !warned) {
			plog::Warn("LAN progress: writer queue full; some events were lost");
			warned = true;
		}
		if (haveWrite) {
			const auto authorize = [](const void* request) noexcept -> bool {
				const auto& work = *static_cast<const HomeWrite*>(request);
				return work.clientId == 0 || lan::TicketActive(work.ticket);
			};
			const bool committed = write.portalNotice
			    ? write.clientId == 0 && g_writer->MarkPortalNotified()
			    : write.portal >= 0
			    ? write.clientId == 0 && g_writer->WritePortal(write.identity.View(), write.portal)
			    : write.aura >= 0
			    ? write.clientId == 0 && g_writer->WriteAura(write.identity.View(), write.aura)
			    : write.footsteps >= 0
			    ? write.clientId == 0 && g_writer->WriteFootsteps(write.identity.View(), write.footsteps)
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
		g_saveDir = SaveDirectory(context);
		if (g_saveDir.empty()) {
			plog::Warn("player persistence: could not resolve the mod's save directory");
			return false;
		}
		std::filesystem::create_directories(g_saveDir);
		g_database = g_saveDir / "pd2r-player.sqlite3";
		g_writer = OpenPlayerStore(g_database);
		if (g_writer) {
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

auto ResolveHomeIdentity(const char* name, const std::array<uint8_t, 32>* digest, HomeIdentity& identity,
                         int64_t* fileCreatedUnixSeconds, ProgressMode* mode) noexcept -> bool {
	if (g_saveDir.empty() || !sethome::SafeName(name)) {
		return false;
	}
	try {
		const auto path = g_saveDir / (std::string(name) + ".d2s");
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
