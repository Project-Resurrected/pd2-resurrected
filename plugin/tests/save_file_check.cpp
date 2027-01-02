// The save file of a character (player_persistence.cpp): found and read for every name D2R allows, in a folder of its own.
// And the Season Challenges totals, which the panel adds up again only after a fact changed (#4137).
// And the Season Challenge facts file in that folder: written at each game's end, Recreate Game included (#4147).
#include "../core-rules/player_persistence.cpp"

#include <string>

namespace pd2::resources {
auto Read(const D2RL::PluginContext*, std::string_view, std::string*, size_t) noexcept -> bool { return false; }
}  // namespace pd2::resources
namespace pd2::lan {
auto TicketActive(const Ticket&) noexcept -> bool { return false; }
}  // namespace pd2::lan

namespace {

using namespace pd2::persistence;

int failures = 0;
void check(const char* label, bool ok) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", label);
	failures += ok ? 0 : 1;
}

// As D2R writes it: a wide name, and the header's version and status byte.
void Save(const wchar_t* file, bool hardcore) {
	uint8_t head[0x20] = {0x55, 0xaa, 0x55, 0xaa, 0x69};
	head[0x14] = hardcore ? 4 : 0;
	const HANDLE handle = CreateFileW((g_saveDir / file).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
	DWORD written = 0;
	check("the test's save is written", handle != INVALID_HANDLE_VALUE && WriteFile(handle, head, sizeof(head), &written, nullptr));
	CloseHandle(handle);
}

void Character(const char* name, const wchar_t* file, bool hardcore) {
	Save(file, hardcore);
	check("the mode is read from its save", ReadSaveMode(name) == (hardcore ? ProgressMode::Hardcore : ProgressMode::Softcore));
	HomeIdentity identity {};
	int64_t created = 0;
	const bool found = ResolveHomeIdentity(name, nullptr, identity, &created);
	check("its identity is found", found && identity.key[0] && created > 0);
	check("its home town is kept", found && OpenPlayerStore(g_database)->WriteHome(identity.View(), 3) && ReadHome(identity) == 3);
}

// The totals' version as the panel asks for it: the one it holds means nothing new
void ChallengeVersions() {
	std::thread writer;  // never started: only its pointer says that the facts are on
	g_worker = &writer;
	g_hintPath = g_saveDir / "pd2r-session.json";
	pd2::alpha::Facts facts;
	const auto asked = [&](uint64_t known) { return ChallengeTotals("alpha-s1", facts, known); };
	RecordChallengeFact(ProgressMode::Softcore, pd2::alpha::LevelKey, 80);
	RecordChallengeFact(ProgressMode::Softcore, "kill:544@hell", 1);
	const uint64_t first = asked(0);
	check("the totals hold the level and the kill", facts[pd2::alpha::LevelKey] == 80 && facts["kill:544@hell"] == 1);
	for (int kill = 0; kill < 100; ++kill) RecordChallengeFact(ProgressMode::Softcore, pd2::alpha::LevelKey, 80);
	check("100 kills at the same level are nothing new", asked(first) == first);
	RecordChallengeFact(ProgressMode::Softcore, pd2::alpha::LevelKey, 81);
	const uint64_t second = asked(first);
	check("a level up is", second != first && facts[pd2::alpha::LevelKey] == 81);
	RecordChallengeFact(ProgressMode::Softcore, "kill:544@hell", 1);
	check("a second kill of a boss is", asked(second) != second && facts["kill:544@hell"] == 2);
	RecordChallengeFact(ProgressMode::Hardcore, pd2::alpha::LevelKey, 12);
	check("the other mode's first level is", asked(second + 1) != second + 1 && facts[pd2::alpha::LevelKey] == 81);
	g_hintPath.clear();
	g_worker = nullptr;
	for (auto& earned : g_earned) earned.clear();
}

auto Text(const wchar_t* file) -> std::string { return ReadSmall(g_saveDir / file).value_or(""); }

// The writer thread has published this generation of the session hint; the facts go to disk before it
auto Published(int generation) -> bool {
	for (int i = 0; i < 500; ++i) {
		if (Text(L"pd2r-session.json").find("\"generation\":" + std::to_string(generation) + ",") != std::string::npos) return true;
		Sleep(10);
	}
	return false;
}

void Facts() {
	constexpr wchar_t File[] = L"pd2r-challenges-softcore.txt";
	const std::string track = "pd2r-challenge-track 1\nseason alpha-s1\nrevision 1\nstate open\n";
	check("the test's season is open", WriteAtomic(g_saveDir / pd2::alpha::TrackFile, track.data(), track.size()));
	g_writer = OpenPlayerStore(g_database);
	g_hintPath = g_saveDir / pd2::alpha::HintFile;
	g_worker = new std::thread(RunWriter);
	QueueSessionHint(true);
	check("the first game starts", Published(1) && Text(File).empty());
	RecordChallengeFact(ProgressMode::Softcore, "kill:910", 1);
	CheckpointPlayerPersistence();  // Recreate Game: the old game settles and the new one starts, with no "left"
	QueueSessionHint(true);
	check("a recreated game has the last game's kill on disk", Published(2) && Text(File).find("kill:910 1") != std::string::npos);
	RecordChallengeFact(ProgressMode::Softcore, "kill:910", 1);
	QueueSessionHint(false);
	check("Save and Exit adds the next one", Published(3) && Text(File).find("kill:910 2") != std::string::npos);
	DeleteFileW((g_saveDir / File).c_str());
	QueueSessionHint(true);
	check("a game start with nothing new writes no file", Published(4) && Text(File).empty());
	StopPlayerPersistence();
}

}  // namespace

int main() {
	wchar_t temp[MAX_PATH];
	GetTempPathW(MAX_PATH, temp);
	g_saveDir = std::filesystem::path(temp) / (L"pd2r-save-file-check-" + std::to_wstring(GetCurrentProcessId()));
	std::filesystem::create_directories(g_saveDir);
	g_database = g_saveDir / "pd2r-player.sqlite3";
	check("the store opens", OpenPlayerStore(g_database) != nullptr);

	Character("Lutbag", L"Lutbag.d2s", true);
	Character("Bj\xC3\xB6rn", L"Bj\u00F6rn.d2s", false);
	Character("\xD0\x92\xD0\xB0\xD0\xBD\xD1\x8F", L"\u0412\u0430\u043D\u044F.d2s", true);
	Character("\xED\x95\x9C\xEA\xB8\x80", L"\uD55C\uAE00.d2s", true);
	std::string longest;
	std::wstring file;
	for (int i = 0; i < 15; ++i) longest += "\xEA\xB0\x80", file += L'\uAC00';
	Character(longest.c_str(), (file + L".d2s").c_str(), false);

	HomeIdentity identity {};
	check("a name without a save has none", !ResolveHomeIdentity("Nobody", nullptr, identity) && ReadSaveMode("Nobody") == ProgressMode::Unknown);
	check("broken UTF-8 has none", !ResolveHomeIdentity("Bj\xC3", nullptr, identity) && !ResolveHomeIdentity("..\\Lutbag", nullptr, identity));

	ChallengeVersions();
	Facts();

	std::error_code ignored;
	std::filesystem::remove_all(g_saveDir, ignored);
	std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
