// The save file of a character (player_persistence.cpp): found and read for every name D2R allows, in a folder of its own.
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

	std::error_code ignored;
	std::filesystem::remove_all(g_saveDir, ignored);
	std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
