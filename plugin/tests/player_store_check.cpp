#include "player_store.h"
#include "account_appearance.h"
#include "character_time_reply.h"
#include "combat_stats.h"
#include "cosmetics/choices.h"
#include "cosmetics/chronicle.h"

#include <sqlite3.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;
using namespace pd2::persistence;

constexpr int64_t PortalMillion = 1'000'000;  // the retired Angelic Portal's old unlock (#3537)

static_assert(pd2::combat::TierOrDungeon(878) == LanCounter::MapBosses);        // IceBoss
static_assert(pd2::combat::TierOrDungeon(764) == LanCounter::DungeonBosses);   // fingermageboss
static_assert(pd2::combat::TierOrDungeon(1079) == LanCounter{});               // Zhar's miniboss
static_assert(pd2::combat::FortifyBoss(1079) && pd2::combat::FortifyBoss(878));
static_assert(!pd2::combat::FortifyBoss(0));                                    // ordinary skeleton

static_assert(pd2::combat::SoloTier2(LanCounter::DiabloClone, 1, 2) == LanCounter::DiabloCloneTier2);
static_assert(pd2::combat::SoloTier2(LanCounter::Rathma, 1, 2) == LanCounter::RathmaTier2);
static_assert(pd2::combat::SoloTier2(LanCounter::Lucion, 1, 2) == LanCounter::LucionTier2);
static_assert(pd2::combat::SoloTier2(LanCounter::DiabloClone, 2, 2) == LanCounter{});
static_assert(pd2::combat::SoloTier2(LanCounter::Rathma, 1, 1) == LanCounter{});
static_assert(pd2::combat::SoloTier2(LanCounter::Lucion, 1, 0) == LanCounter{});
static_assert(pd2::combat::SoloTier2(LanCounter::Diablo, 1, 2) == LanCounter{});

int main() {
	const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
	const auto root = fs::temp_directory_path() / ("pd2r-player-store-" + std::to_string(stamp));
	if (!fs::create_directory(root)) {
		return 1;
	}
	const auto path = root / "profile.sqlite3";
	const auto backup = root / "profile.sqlite3.backup";
	const CharacterKey local {"local", "save-a"};
	const CharacterKey another {"local", "save-b"};
	const CharacterKey guest {"lan-guest", "save-a"};

	int failures = 0;
	const auto check = [&](const char* label, bool ok) {
		std::printf("%s  %s\n", ok ? "PASS" : "FAIL", label);
		failures += !ok;
	};
	const auto execute = [&](const char* sql) {
		sqlite3* db = nullptr;
		const bool ok = sqlite3_open(path.string().c_str(), &db) == SQLITE_OK &&
		                sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
		sqlite3_close(db);
		return ok;
	};
	// The canonical schema 13 cosmetic tables, rebuilt from cosmetic_choice to simulate older profiles.
	const auto toV13 = [&](const char* more = "") {
		return execute(
		    "CREATE TABLE cosmetic_aura (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
		    "choice INTEGER NOT NULL CHECK(choice IN (0,1,2,4,6,8)),"
		    "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;"
		    "CREATE TABLE cosmetic_portal_wake (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
		    "choice INTEGER NOT NULL CHECK(choice IN (0,1,2,3,4,5)),"
		    "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;"
		    "ALTER TABLE cosmetic_portal_wake RENAME TO cosmetic_portal;"
		    "CREATE TABLE cosmetic_footsteps (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
		    "choice INTEGER NOT NULL CHECK(choice IN (1,2,3,4)),"
		    "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;"
		    "INSERT INTO cosmetic_aura SELECT account_id,character_id,choice FROM cosmetic_choice WHERE category='aura';"
		    "INSERT INTO cosmetic_portal SELECT account_id,character_id,choice FROM cosmetic_choice WHERE category='portal';"
		    "INSERT INTO cosmetic_footsteps SELECT account_id,character_id,choice FROM cosmetic_choice WHERE category='footsteps';"
		    "DROP TABLE cosmetic_choice; PRAGMA user_version=13;") && execute(more);
	};
	using pd2::playtime::GuestTimeReply;
	using pd2::playtime::ParseGuestTimeReply;
	const auto elapsedReply = ParseGuestTimeReply("0 30");
	const auto usageReply = ParseGuestTimeReply("2 0");
	check("guest time display accepts only fixed kinds and bounded nonnegative integers",
	      elapsedReply && elapsedReply->kind == GuestTimeReply::Played && elapsedReply->value == 30 &&
	      usageReply && usageReply->kind == GuestTimeReply::PlayedUsage &&
	      !ParseGuestTimeReply("0 other player") && !ParseGuestTimeReply("0 30 extra") &&
	      !ParseGuestTimeReply("0 -1") && !ParseGuestTimeReply("0 9223372036854775808") &&
	      !ParseGuestTimeReply("2 42") && !ParseGuestTimeReply("5 0"));
	auto writer = OpenPlayerStore(path);
	check("version zero migrates to a writable schema", writer != nullptr);
	if (!writer) {
		return 1;
	}
	check("unset home", writer->ReadHome(local) == 0);
	check("only the confirmed locator, file identity and snapshot resolve the UUID",
	      execute("INSERT INTO identity_profile VALUES(1,'11111111-1111-4111-8111-111111111111');"
	              "INSERT INTO identity_character(id,profile_id,locator,file_key) VALUES("
	              "'22222222-2222-4222-8222-222222222222','11111111-1111-4111-8111-111111111111','Example','known');"
	              "INSERT INTO identity_revision VALUES(1,'22222222-2222-4222-8222-222222222222',"
	              "zeroblob(32),zeroblob(32),X'55AA55AA0600524400000000000000000000000004',X'00');"
	              "UPDATE identity_character SET current_revision=1;"));
	std::array<uint8_t, 32> digest {}, wrong {};
	wrong[0] = 1;
	char owner[37] {}, id[80] {};
	check("lookup verifies an enrolled local identity",
	      writer->ResolveIdentity("example", "known", &digest, owner, id) == ManagedIdentity::Verified &&
	      std::string_view(id) == "22222222-2222-4222-8222-222222222222" &&
	      writer->ResolveIdentity("Example", "replacement", &digest, owner, id) == ManagedIdentity::Unverified &&
	      writer->ResolveIdentity("Example", "known", &wrong, owner, id) == ManagedIdentity::Unverified &&
	      writer->ResolveIdentity("Unenrolled", "known", &digest, owner, id) == ManagedIdentity::Unmanaged);
	check("uncommitted destination does not fall back to the legacy key",
	      execute("INSERT INTO identity_publish VALUES(1,'22222222-2222-4222-8222-222222222222',"
	              "1,'Example','Destination',NULL,NULL);") &&
	      writer->ResolveIdentity("Destination", "known", &digest, owner, id) == ManagedIdentity::Unverified &&
	      execute("DELETE FROM identity_publish;"));


	check("commits by character and account", writer->WriteHome(local, 5) && writer->WriteHome(guest, 2) &&
	      writer->ReadHome(local) == 5 && writer->ReadHome(another) == 0 && writer->ReadHome(guest) == 2);
	{
		auto reader = ReadPlayerStore(path);
		check("read-only join sees committed data", reader && reader->ReadHome(local) == 5);
		check("stale write denied in transaction",
		      !writer->WriteHome(local, 2, [](const void*) noexcept { return false; }) && writer->ReadHome(local) == 5);
	}
	check("force failure between account and character writes",
	      execute("CREATE TRIGGER reject_character BEFORE INSERT ON character BEGIN SELECT RAISE(ABORT,'test'); END;") &&
	      !writer->WriteHome({"rollback", "save-a"}, 3) &&
	      execute("CREATE TRIGGER prove_rollback BEFORE INSERT ON account WHEN NEW.id='rollback' "
	              "AND EXISTS(SELECT 1 FROM account WHERE id='rollback') BEGIN SELECT RAISE(ABORT,'leaked'); END;"
	              "DROP TRIGGER reject_character;") &&
	      writer->WriteHome({"rollback", "save-a"}, 3));
	const CharacterKey host {owner, id};
	const CharacterKey firstGuest {"33333333-3333-4333-8333-333333333333", id};
	const CharacterKey nextGuest {"44444444-4444-4444-8444-444444444444", id};
	const auto counter = LanCounter::MonsterKills;
	const ProgressSession firstSession {1};
	const ProgressSession nextSession {2};
	const LanEvent events[] = {{host, firstSession, counter, 28, 1, false},
	                           {firstGuest, firstSession, counter, 29, 1, true},
	                           {nextGuest, firstSession, counter, 30, 1, true},
	                           {firstGuest, nextSession, counter, 29, 1, true}};
	check("host and same character ID under independent profiles stay separate",
	      writer->WriteLanEvents(events) == LanWriteResult::Committed && writer->ReadLanTotal(host, counter) == 1 &&
	      writer->ReadLanTotal(firstGuest, counter) == 2 && writer->ReadLanTotal(nextGuest, counter) == 1);
	const LanEvent duplicate[] = {{nextGuest, firstSession, counter, 29, 7, true},
	                              {host, nextSession, counter, 28, 7, true}};
	check("replay and host-profile guest clone cannot inflate totals",
	      writer->WriteLanEvents(events) == LanWriteResult::Committed && writer->WriteLanEvents(duplicate) == LanWriteResult::Committed &&
	      writer->ReadLanTotal(host, counter) == 1 &&
	      writer->ReadLanTotal({firstGuest.account, {}}, counter) == 2 &&
	      writer->ReadLanTotal(nextGuest, counter) == 1);
	const LanEvent rollback[] = {{firstGuest, nextSession, counter, 31, 1, true},
	                             {nextGuest, nextSession, counter, 32, 1, true}};
	check("failed batch rolls back the dedup ledger and all totals",
	      execute("CREATE TRIGGER reject_progress BEFORE INSERT ON lan_progress "
	              "WHEN NEW.profile_id='44444444-4444-4444-8444-444444444444' "
	              "BEGIN SELECT RAISE(ABORT,'test'); END;") &&
	      writer->WriteLanEvents(rollback) == LanWriteResult::Failed && writer->ReadLanTotal(firstGuest, counter) == 2 &&
	      execute("DROP TRIGGER reject_progress;") && writer->WriteLanEvents(rollback) == LanWriteResult::Committed &&
	      writer->ReadLanTotal(firstGuest, counter) == 3 && writer->ReadLanTotal(nextGuest, counter) == 2);
	sqlite3* lock = nullptr;
	const bool opened = sqlite3_open(path.string().c_str(), &lock) == SQLITE_OK;
	const bool reserved = opened && sqlite3_exec(lock, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) == SQLITE_OK;
	const LanEvent delayed[] = {{firstGuest, nextSession, counter, 33, 1, true}};
	const auto playtime = LanCounter::PlaytimeSeconds;
	const LanEvent delayedBirth[] = {{host, nextSession, playtime, 0, 0, false, 2000}};
	check("SQLite contention asks for retry without consuming the event or storing birth",
	      reserved && writer->WriteLanEvents(delayed) == LanWriteResult::Retry &&
	      writer->WriteLanEvents(delayedBirth) == LanWriteResult::Retry &&
	      writer->ReadLanTotal(firstGuest, counter) == 3 && writer->ReadTimes(host)->createdUnixSeconds == 0);
	unsigned attempts = 0;
	const auto recovered = CommitProgressBatch(*writer, delayed, [] { return false; }, [&] {
		if (++attempts == 5 && reserved) sqlite3_exec(lock, "ROLLBACK", nullptr, nullptr, nullptr);
	});
	check("accepted combat-only batch survives more than three busy retries", recovered == LanWriteResult::Committed && attempts == 5);
	sqlite3_close(lock);
	check("the same batch commits once after contention clears",
	      writer->WriteLanEvents(delayed) == LanWriteResult::Committed &&
	      writer->WriteLanEvents(delayed) == LanWriteResult::Committed &&
	      writer->ReadLanTotal(firstGuest, counter) == 4);
	check("bad value leaves the committed row", !writer->WriteHome(local, 6) && writer->ReadHome(local) == 5);
	check("replica birth seeds a previously enrolled character without adding playtime",
	      writer->WriteLanEvents(delayedBirth) == LanWriteResult::Committed &&
	      writer->WriteLanEvents(delayedBirth) == LanWriteResult::Committed &&
	      writer->ReadTimes(host)->createdUnixSeconds == 2000 && writer->ReadLanTotal(host, playtime) == 0);
	const auto clock = LanCounter::PlaytimeSeconds;
	const LanEvent elapsed[] = {{local, firstSession, clock, 0, 0, false, 1000},
	                            {local, firstSession, clock, 1, 12, false},
	                            {local, nextSession, clock, 1, 8, false, 4000},
	                            {firstGuest, nextSession, clock, 2, 11, true}};
	check("playtime adds across sessions and keeps the original creation date",
	      writer->WriteLanEvents(elapsed) == LanWriteResult::Committed &&
	      writer->WriteLanEvents(elapsed) == LanWriteResult::Committed &&
	      writer->ReadLanTotal(local, clock) == 20 && writer->ReadTimes(local)->createdUnixSeconds == 1000 &&
	      writer->ReadLanTotal({local.account, {}}, clock) == 20 &&
	      writer->ReadLanTotal(firstGuest, clock) == 11 && writer->ReadTimes(firstGuest)->createdUnixSeconds == 0 &&
	      writer->ReadLanTotal(firstGuest, counter) == 4);
	const auto firstClock = writer->ReadTimes(local, firstSession);
	const auto nextClock = writer->ReadTimes(local, nextSession);
	check("the active session subtotal is distinct from the lifetime total",
	      firstClock && nextClock && firstClock->playedSeconds == 20 && firstClock->sessionSeconds == 12 &&
	      nextClock->playedSeconds == 20 && nextClock->sessionSeconds == 8);
	const uint64_t killId = (uint64_t{20} << 32) | 101;
	const LanEvent boss[] = {{local, nextSession, counter, killId, 1, false},
	                         {local, nextSession, LanCounter::DiabloClone, killId, 1, false},
	                         {local, nextSession, LanCounter::DiabloCloneTier2, killId, 1, false}};
	const LanEvent revived {local, nextSession, counter, killId + (uint64_t{1} << 32), 2, false};
	check("a replayed tier 2 kill commits once and a resurrected unit can earn a new kill",
	      writer->WriteLanEvents(boss) == LanWriteResult::Committed &&
	      writer->WriteLanEvents(boss) == LanWriteResult::Committed &&
	      writer->WriteLanEvents({&revived, 1}) == LanWriteResult::Committed &&
	      writer->ReadLanTotal({local.account, {}}, counter) == 3);
	const auto totals = writer->ReadCombatTotals(local);
	char report[180] {};
	check("the character report reads and formats the displayed tier subset",
	      totals && (*totals)[static_cast<size_t>(counter)] == 3 &&
	      pd2::combat::FormatKills("dclone", *totals, report, sizeof(report)) &&
	      std::string_view(report) == "Solo Diablo Clone Kills: 1, Tier 2: 1" &&
	      !pd2::combat::FormatKills("missing", *totals, report, sizeof(report)));
	pd2::combat::Display display;
	display.view = pd2::combat::View::AllStats;
	const auto rejects = [&](auto change) {
		auto invalid = display;
		change(invalid);
		return !pd2::combat::ValidDisplay(invalid);
	};
	check("guest display requires a known version, view, nonnegative values and valid boss subsets",
	      pd2::combat::ValidDisplay(display) &&
	      rejects([](auto& d) { ++d.version; }) &&
	      rejects([](auto& d) { d.view = static_cast<pd2::combat::View>(99); }) &&
	      rejects([](auto& d) { d.played = -1; }) &&
	      rejects([](auto& d) { d.totals[static_cast<size_t>(LanCounter::Deaths)] = -1; }) &&
	      rejects([](auto& d) { d.totals[static_cast<size_t>(LanCounter::DiabloCloneTier2)] = 1; }) &&
	      rejects([](auto& d) { d.totals[static_cast<size_t>(LanCounter::PlayerKills)] = 1; }) &&
	      rejects([](auto& d) { d.totals[static_cast<size_t>(LanCounter::UberAncients)] = 1; }));
	display.played = 25;
	display.totals.fill(10);
	display.view = pd2::combat::View::Deaths;
	const auto deathsReport = pd2::combat::ReportForGuest(display);
	display.view = static_cast<pd2::combat::View>(6); // /kills maps
	const auto mapReport = pd2::combat::ReportForGuest(display);
	display.view = pd2::combat::View::KillUsage;
	const auto usageReport = pd2::combat::ReportForGuest(display);
	check("narrow guest replies disclose only requested character history",
	      deathsReport.played == 0 && std::ranges::count(deathsReport.totals, 10) == 1 &&
	      deathsReport.totals[static_cast<size_t>(LanCounter::Deaths)] == 10 &&
	      mapReport.played == 0 && std::ranges::count(mapReport.totals, 10) == 1 &&
	      mapReport.totals[static_cast<size_t>(LanCounter::MapBosses)] == 10 &&
	      usageReport.played == 0 && usageReport.totals == CombatTotals{});
	std::vector<std::string> lines;
	if (totals) {
		pd2::combat::FormatAllStats(*totals, "Test", "Time Played: 20s",
		                            [&](const char* line) { lines.emplace_back(line); });
	}
	check("allstats delivers all thirteen lines in PD2 order including zero counters",
	      lines.size() == 13 && lines.front() == "All character stats for Test" && lines[1] == "Time Played: 20s" &&
	      lines[2] == "Deaths: 0" && lines[3] == "Monster Kills: 3" && lines[4] == "Solo Diablo Clone Kills: 1, Tier 2: 1" &&
	      lines[8] == "Uber Ancients Kills: 0" && lines[12] == "Player Kills: 0");
	lines.clear();
	if (totals) {
		pd2::combat::FormatAllStats(*totals, "Test", "Time Played: 20s",
		                            [&](const char* line) { lines.emplace_back(line); }, true);
	}
	check("accountstats uses the S14 account heading and all thirteen lines",
	      lines == std::vector<std::string> {"All Account stats for \xEE\x81\xBE" "4Test", "Time Played: 20s", "Deaths: 0",
	          "Monster Kills: 3", "Solo Diablo Clone Kills: 1, Tier 2: 1", "Solo Rathma Kills: 0, Tier 2: 0",
	          "Solo Lucion Kills: 0, Tier 2: 0", "Uber Tristram Kills: 0", "Uber Ancients Kills: 0", "Map Boss Kills: 0",
	          "Dungeon Boss Kills: 0", "Act Boss Kills: Andariel: 0, Duriel: 0, Mephisto: 0, Diablo: 0, Baal: 0",
	          "Player Kills: 0"});
	display.view = pd2::combat::View::AccountStats;
	check("account reports have no guest-to-host display message", !pd2::combat::ValidDisplay(display));

	const ProgressSession accountSession {9};
	const LanEvent accountEvents[] = {
	    {local, accountSession, counter, 118, 5, false, {}, ProgressMode::Softcore},
	    {another, accountSession, counter, 119, 7, false, {}, ProgressMode::Softcore},
	    {host, accountSession, counter, 120, 11, false, {}, ProgressMode::Hardcore},
	    {nextGuest, accountSession, counter, 121, 99, true, {}, ProgressMode::Softcore},
	    {another, accountSession, clock, 122, 8, false, {}, ProgressMode::Softcore},
	};
	check("mode-tagging and duplicate events commit once",
	      writer->WriteLanEvents(accountEvents) == LanWriteResult::Committed &&
	      writer->WriteLanEvents(accountEvents) == LanWriteResult::Committed &&
	      execute("UPDATE identity_character SET locator=NULL"));
	const auto softcore = writer->ReadAccountTotals(ProgressMode::Softcore, accountSession);
	const auto hardcore = writer->ReadAccountTotals(ProgressMode::Hardcore);
	check("account includes multiple locals and retired managed progress and excludes guest profiles",
	      softcore && hardcore && softcore->combat[1] == 15 && softcore->playedSeconds == 28 &&
	      softcore->sessionSeconds == 8 && hardcore->combat[1] == 12 &&
	      !writer->ReadAccountTotals(ProgressMode::Unknown));
	check("restore test locator", execute("UPDATE identity_character SET locator='Example'"));
	check("online backup sees committed data", BackupPlayerStore(path));
	auto snapshot = ReadPlayerStore(backup);
	check("backup opens on its own", snapshot && snapshot->ReadHome(local) == 5 &&
	      snapshot->ReadLanTotal(firstGuest, counter) == 4);
	snapshot.reset();
	auto second = OpenPlayerStore(path);
	check("two connections see committed updates", second && second->WriteHome(local, 0) &&
	      writer->ReadHome(local) == 0 && writer->ReadHome(guest) == 2);
	second.reset();
	writer.reset();
	auto reopened = ReadPlayerStore(path);
	check("clear and playtime persist across reopen", reopened && reopened->ReadHome(local) == 0 &&
	      reopened->ReadLanTotal(local, clock) == 20 && reopened->ReadTimes(local)->createdUnixSeconds == 1000);
	reopened.reset();
	check("future version is preserved", execute("PRAGMA user_version=999") && !OpenPlayerStore(path) &&
	      !BackupPlayerStore(path) && execute("PRAGMA user_version=14"));
	const auto unrelated = root / "unrelated.sqlite3";
	{
		std::ofstream file(unrelated, std::ios::binary);
		file << "preserve corrupt database";
	}
	check("corrupt file is preserved", !OpenPlayerStore(unrelated) && fs::file_size(unrelated) == 25);
	fs::copy_file(backup, path, fs::copy_options::overwrite_existing);
	auto restored = ReadPlayerStore(path);
	check("restored backup recovers the preference", restored && restored->ReadHome(local) == 5);
	restored.reset();
	check("version five history includes solo, incomplete and unrelated guest records",
	      toV13("DROP TABLE cosmetic_footsteps; DROP TABLE cosmetic_portal; DROP TABLE cosmetic_notice; DROP TABLE cosmetic_aura; PRAGMA user_version=5;"
	              "INSERT INTO lan_progress VALUES('local','retro',zeroblob(16),3,2,NULL),"
	              "('local','retro',zeroblob(16),4,1,NULL),('local','retro',zeroblob(16),5,1,NULL),"
	              "('local','other',zeroblob(16),6,1,NULL),('local','retro',randomblob(16),6,1,NULL),"
	              "('aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa','guest',zeroblob(16),7,1,NULL),"
	              "('aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa','guest',zeroblob(16),8,1,NULL);"));
	auto upgraded = OpenPlayerStore(path);
	check("retroactive credit requires matching local solo and tier records",
	      upgraded && upgraded->ReadAura(local)->unlocked == (1 << 4) && !upgraded->WriteAura(local, 6) &&
	      !upgraded->WriteAura(local, 8) && !upgraded->WriteAura(local, 255) && upgraded->WriteAura(local, 4));
	// #3510: a confirmed Season Challenges milestone grants its reward's choice on every character of the account; the
	// per-character choice survives a restart and stays the character's own. Without the grant it reads as None and is
	// refused, its row kept, so it returns with the grant.
	ChallengeGrants = 1u << 6;
	check("a challenge grant unlocks its choice for the character that picks it",
	      upgraded->WriteAura(local, 6) && upgraded->ReadAura(local)->selected == 6 &&
	      upgraded->ReadAura({"local", "never"})->selected == AuraChoice::None);
	upgraded.reset();
	upgraded = OpenPlayerStore(path);
	check("a challenge reward choice survives a restart", upgraded && upgraded->ReadAura(local)->selected == 6);
	ChallengeGrants = 0;
	check("without the grant the choice reads as None and cannot be written",
	      upgraded->ReadAura(local)->selected == AuraChoice::None && !upgraded->WriteAura(local, 6));
	ChallengeGrants = 1u << 6;
	check("the grant restores the stored choice", upgraded->ReadAura(local)->selected == 6 && upgraded->WriteAura(local, 4));
	ChallengeGrants = 0;
	check("managed and offline histories share unlocks across modes, with independent selections",
	      execute("INSERT INTO lan_progress SELECT id,'hc',zeroblob(16),5,1,NULL FROM identity_profile;"
	              "INSERT INTO lan_progress SELECT id,'hc',zeroblob(16),6,1,NULL FROM identity_profile;"
	              "INSERT INTO progress_mode SELECT id,'hc',2 FROM identity_profile;"
	              "INSERT INTO lan_progress VALUES('local','sc',zeroblob(16),7,1,NULL),('local','sc',zeroblob(16),8,1,NULL);"
	              "INSERT INTO progress_mode VALUES('local','sc',1);") &&
	      upgraded->WriteAura(another, 6) && upgraded->WriteAura(host, 8) &&
	      upgraded->ReadAura(another)->selected == 6 && upgraded->ReadAura(local)->selected == 4 &&
	      upgraded->ReadAura(host)->selected == 8 && upgraded->WriteAura(local, 0) &&
	      upgraded->ReadAura(local)->selected == 0 && upgraded->ReadHome(local) == 5 &&
	      upgraded->ReadLanTotal({"local","retro"}, LanCounter::DiabloClone) == 2);
	check("simulate a v6 profile with 999,999 kills, including a deleted file and retired HC character",
	      toV13("DROP TABLE cosmetic_footsteps; DROP TABLE cosmetic_portal; DROP TABLE cosmetic_notice; PRAGMA user_version=6;"
	              "UPDATE identity_character SET locator=NULL;"
	              "INSERT INTO lan_progress VALUES('local','deleted',zeroblob(16),1,999972,NULL);"));
	upgraded.reset();
	upgraded = OpenPlayerStore(path);
	check("prepare two previous portal choices before the v10 migration",
	      upgraded && upgraded->WritePortal(local, PortalChoice::Blue) &&
	      upgraded->WritePortal(host, PortalChoice::Chronicle));
	upgraded.reset();
	check("rebuild the v9 portal constraint and preserve previous choices",
	      toV13("CREATE TABLE portal_old (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
	              "choice INTEGER NOT NULL CHECK(choice IN (0,1,2,3)),"
	              "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;"
	              "INSERT INTO portal_old SELECT * FROM cosmetic_portal; DROP TABLE cosmetic_portal;"
	              "ALTER TABLE portal_old RENAME TO cosmetic_portal; PRAGMA user_version=9;") &&
	      !execute("UPDATE cosmetic_portal SET choice=4") && !ReadPlayerStore(path));
	upgraded = OpenPlayerStore(path);
	check("v9 portal preferences survive expansion unchanged",
	      upgraded && upgraded->ReadPortal(local)->selected == PortalChoice::Blue &&
	      upgraded->ReadPortal(host)->selected == PortalChoice::Chronicle &&
	      upgraded->WritePortal(local, 0) && upgraded->WritePortal(host, 0));
	check("prepare previous footsteps choices", upgraded->WriteFootsteps(firstGuest, FootstepsChoice::None) &&
	      upgraded->WriteFootsteps(nextGuest, FootstepsChoice::Chronicle));
	upgraded.reset();
	check("rebuild the v10 footsteps constraint",
	      toV13("CREATE TABLE steps_old (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
	              "choice INTEGER NOT NULL CHECK(choice IN (1,2)),"
	              "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;"
	              "INSERT INTO steps_old SELECT * FROM cosmetic_footsteps; DROP TABLE cosmetic_footsteps;"
	              "ALTER TABLE steps_old RENAME TO cosmetic_footsteps; PRAGMA user_version=10;") &&
	      !execute("UPDATE cosmetic_footsteps SET choice=3") && !ReadPlayerStore(path));
	upgraded = OpenPlayerStore(path);
	check("v10 footsteps survive by account for identical character keys",
	      upgraded && upgraded->ReadFootsteps(firstGuest)->stored &&
	      upgraded->ReadFootsteps(firstGuest)->selected == FootstepsChoice::None &&
	      upgraded->ReadFootsteps(nextGuest)->selected == FootstepsChoice::Chronicle);
	const pd2::appearance::Account genesisOnly = [] {
		pd2::appearance::Account a;
		a.looks[0] = {"genesis_footsteps", pd2::appearance::Permanent};
		return a;
	}();
	pd2::appearance::Publish(genesisOnly);
	check("prepare a v11 Genesis choice", upgraded->WriteFootsteps(firstGuest, FootstepsChoice::Genesis));
	upgraded.reset();
	check("rebuild the v11 footsteps constraint",
	      toV13("CREATE TABLE steps_old (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
	              "choice INTEGER NOT NULL CHECK(choice IN (1,2,3)),"
	              "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;"
	              "INSERT INTO steps_old SELECT * FROM cosmetic_footsteps; DROP TABLE cosmetic_footsteps;"
	              "ALTER TABLE steps_old RENAME TO cosmetic_footsteps; PRAGMA user_version=11;") &&
	      !execute("UPDATE cosmetic_footsteps SET choice=4") && !ReadPlayerStore(path));
	upgraded = OpenPlayerStore(path);
	check("v11 Genesis, None and Chronicle choices survive the Angelic upgrade",
	      upgraded && upgraded->ReadFootsteps(firstGuest)->selected == FootstepsChoice::Genesis &&
	      upgraded->ReadFootsteps(nextGuest)->selected == FootstepsChoice::Chronicle &&
	      upgraded->WriteFootsteps(firstGuest, FootstepsChoice::None));
	pd2::appearance::Unpublish();
	check("the retired Angelic portal (#3537) cannot be equipped one kill early",
	      upgraded && !upgraded->WritePortal(local, PortalChoice::Retired));
	ChallengeGrants = InvaderGrant;
	check("confirmed capstone grants only Black Invader", !upgraded->WritePortal(local, 2) &&
	      upgraded->WritePortal(local, PortalChoice::Invader) && upgraded->ReadPortal(local)->selected == PortalChoice::Invader);
	upgraded.reset();
	upgraded = OpenPlayerStore(path);
	check("the v10 choice survives reopening", upgraded && upgraded->ReadPortal(local)->selected == PortalChoice::Invader);
	ChallengeGrants = 0;
	check("without confirmation the saved choice is dormant", upgraded->ReadPortal(local)->selected == 0 &&
	      !upgraded->WritePortal(local, PortalChoice::Invader));
	ChallengeGrants = InvaderGrant;
	check("reconfirmation restores the saved choice", upgraded->ReadPortal(local)->selected == PortalChoice::Invader &&
	      upgraded->WritePortal(local, 0));
	ChallengeGrants = ~0u;
	check("no challenge grant reopens the retired Angelic portal", !upgraded->WritePortal(local, PortalChoice::Retired));
	ChallengeGrants = 0;
	const LanEvent threshold[] = {{local, accountSession, counter, 123, 1, false, {}, ProgressMode::Softcore}};
	const auto accountKills = [&] {  // the old unlock's sum: the local and enrolled profiles' monster kills
		return *upgraded->ReadLanTotal({local.account, {}}, counter) + *upgraded->ReadLanTotal({host.account, {}}, counter);
	};
	check("one million kills count but no longer unlock the Angelic portal or change either character's look",
	      upgraded->WriteLanEvents(threshold) == LanWriteResult::Committed &&
	      accountKills() == PortalMillion &&
	      !upgraded->WritePortal(host, PortalChoice::Retired) && !upgraded->WritePortal(local, PortalChoice::Retired) &&
	      upgraded->ReadPortal(local)->selected == 0 && upgraded->ReadPortal(host)->selected == 0);
	check("an old save's stored Angelic choice and notice stay in the store",
	      execute("INSERT OR REPLACE INTO cosmetic_choice VALUES('local','save-b','portal',2);"
	              "INSERT OR IGNORE INTO cosmetic_notice VALUES('angelic')"));
	ChallengeGrants = InvaderGrant;
	check("a stored Angelic choice reads as the default, even with the capstone grant",
	      upgraded->ReadPortal(another)->selected == PortalChoice::Follow);
	ChallengeGrants = 0;
	const LanEvent fortified[] = {{local, accountSession, counter, 124, 2, false, {}, ProgressMode::Softcore}};
	check("fortified credit stays weighted once; Chronicle and blue are stored preferences, unknown variants refused",
	      upgraded->WriteLanEvents(fortified) == LanWriteResult::Committed &&
	      upgraded->WriteLanEvents(fortified) == LanWriteResult::Committed &&
	      upgraded->ReadAccountTotals(ProgressMode::Softcore)->combat[1] == 18 &&
	      !upgraded->WritePortal(local, -1) && upgraded->WritePortal(host, PortalChoice::Chronicle) &&
	      upgraded->ReadPortal(host)->selected == PortalChoice::Chronicle && upgraded->WritePortal(host, PortalChoice::Blue) &&
	      !upgraded->WritePortal(host, 4) && !upgraded->WritePortal(host, 255) && !upgraded->WritePortal(host, 2) &&
	      upgraded->ReadPortal(host)->selected == PortalChoice::Blue);
	const auto kills = accountKills();
	upgraded.reset();
	upgraded = OpenPlayerStore(path);
	check("historical credit, the old stored Angelic row and independent choices survive reopening",
	      upgraded && kills > PortalMillion && accountKills() == kills &&
	      upgraded->ReadPortal(another)->selected == 0 && !upgraded->WritePortal(another, 2) &&
	      upgraded->ReadPortal(local)->selected == 0 &&
	      upgraded->ReadPortal(host)->selected == PortalChoice::Blue && upgraded->ReadAura(host)->selected == 8 &&
	      upgraded->WriteAura(host, 0) && upgraded->ReadPortal(host)->selected == PortalChoice::Blue &&
	      upgraded->WritePortal(host, 0) && upgraded->ReadPortal(host)->selected == 0 &&
	      execute("UPDATE identity_character SET locator='Example'"));
	const CharacterKey unchosen {"local", "never"};
	check("an unchosen character shows no backlight; None and the Chronicle backlight are stored choices",
	      upgraded->ReadAura(unchosen)->selected == AuraChoice::None && !upgraded->ReadAura(unchosen)->stored &&
	      upgraded->ReadAura(host)->stored && upgraded->WriteAura(host, AuraChoice::None) &&
	      upgraded->ReadAura(host)->selected == AuraChoice::None && upgraded->ReadAura(host)->stored &&
	      upgraded->WriteAura(host, AuraChoice::Chronicle) && upgraded->ReadAura(host)->selected == AuraChoice::Chronicle &&
	      !upgraded->WriteAura(host, 3) && (upgraded->ReadAura(host)->unlocked & (1 << 8)) && upgraded->WriteAura(host, 8));
	pd2::appearance::Account owned;  // a permanent look
	owned.looks[0] = {"genesis_footsteps", pd2::appearance::Permanent};
	const pd2::appearance::Account signedOut;
	pd2::appearance::Publish(owned);
	check("Genesis is per character and available independently of Chronicle",
	      upgraded->ReadFootsteps(host)->genesis && upgraded->WriteFootsteps(host, FootstepsChoice::Genesis) &&
	      upgraded->ReadFootsteps(host)->selected == FootstepsChoice::Genesis && !upgraded->ReadFootsteps(local)->stored &&
	      !upgraded->WriteFootsteps(host, 4));
	pd2::appearance::Publish(signedOut);
	check("another launch without the account grant sees None and cannot equip Genesis",
	      !upgraded->WriteFootsteps(host, FootstepsChoice::Genesis) && upgraded->ReadFootsteps(host)->stored &&
	      upgraded->ReadFootsteps(host)->selected == FootstepsChoice::None);
	ChallengeGrants = ~0u;
	check("no local record unlocks a look that needs the grant",
	      !upgraded->ReadFootsteps(host)->genesis && !upgraded->ReadFootsteps(host)->angelic && !upgraded->ReadBack(host)->wings &&
	      !upgraded->ReadPortal(host)->wake && !upgraded->WriteFootsteps(host, FootstepsChoice::Genesis) &&
	      !upgraded->WriteFootsteps(host, FootstepsChoice::Angelic) && !upgraded->WriteBack(host, BackChoice::Wings) &&
	      !upgraded->WritePortal(host, PortalChoice::Wake) && upgraded->ReadFootsteps(host)->selected == FootstepsChoice::None);
	ChallengeGrants = 0;
	pd2::appearance::Publish(owned);
	check("the preference survives an unentitled launch", upgraded->ReadFootsteps(host)->selected == FootstepsChoice::Genesis);
	pd2::appearance::Account expired;  // the look's own end has passed
	expired.looks[0] = {"genesis_footsteps", 1};
	pd2::appearance::Publish(expired);
	check("an expired look reads None, keeps the stored choice and cannot be equipped",
	      upgraded->ReadFootsteps(host)->selected == FootstepsChoice::None && upgraded->ReadFootsteps(host)->stored &&
	      !upgraded->WriteFootsteps(host, FootstepsChoice::Genesis));
	pd2::appearance::Publish(owned);
	check("the restored look shows the kept choice again", upgraded->ReadFootsteps(host)->selected == FootstepsChoice::Genesis);
	pd2::appearance::Account angelic;  // angelic_footprints alone
	angelic.looks[1] = {"angelic_footprints", pd2::appearance::Permanent};
	pd2::appearance::Publish(angelic);
	check("Angelic is owned on its own: it neither needs nor grants Genesis",
	      upgraded->ReadFootsteps(host)->angelic && !upgraded->ReadFootsteps(host)->genesis &&
	      upgraded->ReadFootsteps(host)->selected == FootstepsChoice::None && !upgraded->WriteFootsteps(host, FootstepsChoice::Genesis) &&
	      upgraded->WriteFootsteps(host, FootstepsChoice::Angelic) &&
	      upgraded->ReadFootsteps(host)->selected == FootstepsChoice::Angelic && !upgraded->WriteFootsteps(host, 5));
	pd2::appearance::Publish(owned);
	check("Genesis alone cannot show or equip Angelic", upgraded->ReadFootsteps(host)->selected == FootstepsChoice::None &&
	      upgraded->ReadFootsteps(host)->stored && !upgraded->WriteFootsteps(host, FootstepsChoice::Angelic));
	angelic.looks[1] = {"angelic_footprints", 1};
	pd2::appearance::Publish(angelic);
	check("a lapsed Angelic reads None and keeps the stored choice",
	      upgraded->ReadFootsteps(host)->selected == FootstepsChoice::None && upgraded->ReadFootsteps(host)->stored &&
	      !upgraded->WriteFootsteps(host, FootstepsChoice::Angelic));
	angelic.looks[1] = {"angelic_footprints", pd2::appearance::Permanent};
	pd2::appearance::Publish(angelic);  // a snapshot is a copy: a renewal is a new publication
	check("the renewed Angelic shows again", upgraded->ReadFootsteps(host)->selected == FootstepsChoice::Angelic);
	upgraded.reset();
	constexpr auto oldPortal =
	    "CREATE TABLE portal_v12 (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
	    "choice INTEGER NOT NULL CHECK(choice IN (0,1,2,3,4)),"
	    "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;"
	    "INSERT INTO portal_v12 SELECT * FROM cosmetic_portal; DROP TABLE cosmetic_portal;"
	    "ALTER TABLE portal_v12 RENAME TO cosmetic_portal;";
	check("a v13 missing both Wake and Back cannot advance",
	      toV13(oldPortal) &&
	      !OpenPlayerStore(path) && !ReadPlayerStore(path) && !execute("UPDATE cosmetic_portal SET choice=5"));
	check("a v12 profile has no Back table or Wake", execute("PRAGMA user_version=12;") && !ReadPlayerStore(path));
	upgraded = OpenPlayerStore(path);
	check("v12 choices survive the shared-table upgrade; Back starts at None",
	      upgraded && upgraded->ReadFootsteps(host)->selected == FootstepsChoice::Angelic &&
	      upgraded->ReadBack(host)->selected == BackChoice::None && !upgraded->ReadBack(host)->wings);
	check("Angelic Footprints does not grant Wings", !upgraded->WriteBack(host, BackChoice::Wings));
	pd2::appearance::Account wings;  // angelic_wings alone
	wings.looks[2] = {"angelic_wings", pd2::appearance::Permanent};
	pd2::appearance::Publish(wings);
	check("Wings equips on its own and leaves the backlight intact",
	      upgraded->ReadBack(host)->wings && !upgraded->ReadFootsteps(host)->angelic &&
	      upgraded->WriteBack(host, BackChoice::Wings) && upgraded->ReadBack(host)->selected == BackChoice::Wings &&
	      upgraded->ReadAura(host)->selected == 8 && upgraded->ReadBack(local)->selected == BackChoice::None &&
	      !upgraded->WriteBack(host, 0) && !upgraded->WriteBack(host, 3));
	wings.looks[2] = {"angelic_wings", 1};
	pd2::appearance::Publish(wings);
	check("lapsed Wings reads None and keeps the stored choice",
	      upgraded->ReadBack(host)->selected == BackChoice::None && !upgraded->WriteBack(host, BackChoice::Wings) &&
	      upgraded->ReadAura(host)->selected == 8);
	wings.looks[2] = {"angelic_wings", pd2::appearance::Permanent};
	pd2::appearance::Publish(wings);
	upgraded.reset();
	upgraded = OpenPlayerStore(path);
	check("the renewed Wings shows again after reopening", upgraded && upgraded->ReadBack(host)->selected == BackChoice::Wings &&
	      upgraded->WriteBack(host, BackChoice::None) && upgraded->ReadBack(host)->selected == BackChoice::None);
	pd2::appearance::Publish(signedOut);
	check("footsteps: unchosen reads None unstored; None and Chronicle store per character; nothing else",
	      upgraded->ReadFootsteps(unchosen)->selected == FootstepsChoice::None && !upgraded->ReadFootsteps(unchosen)->stored &&
	      upgraded->WriteFootsteps(host, FootstepsChoice::Chronicle) && !upgraded->WriteFootsteps(host, 0) &&
	      !upgraded->WriteFootsteps(host, 3) && upgraded->ReadFootsteps(host)->selected == FootstepsChoice::Chronicle &&
	      upgraded->ReadFootsteps(host)->stored && !upgraded->ReadFootsteps(local)->stored &&
	      upgraded->WriteFootsteps(host, FootstepsChoice::None) && upgraded->ReadFootsteps(host)->selected == FootstepsChoice::None &&
	      upgraded->ReadAura(host)->selected == 8);
	pd2::appearance::Publish(wings);
	check("prepare the Wings preview with a Blue portal and Wings",
	      upgraded->WritePortal(host, PortalChoice::Blue) && upgraded->WriteBack(host, BackChoice::Wings));
	upgraded.reset();
	check("an unrecognized v13 with both changes is left untouched",
	      execute("CREATE TABLE cosmetic_back (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
	              "choice INTEGER NOT NULL CHECK(choice IN (1,2)),"
	              "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;"
	              "INSERT INTO cosmetic_back SELECT account_id,character_id,choice FROM cosmetic_choice WHERE category='back';") &&
	      toV13() && !OpenPlayerStore(path) && !ReadPlayerStore(path));
	check("preview v13 has Back and the old portal constraint",
	      execute(oldPortal) && !execute("UPDATE cosmetic_portal SET choice=5") && !ReadPlayerStore(path));
	upgraded = OpenPlayerStore(path);
	check("preview v13 keeps Blue, Wings and the backlight in the shared table",
	      upgraded && upgraded->ReadPortal(host)->selected == PortalChoice::Blue &&
	      upgraded->ReadBack(host)->selected == BackChoice::Wings && upgraded->ReadAura(host)->selected == 8);
	pd2::appearance::Publish(signedOut);
	pd2::appearance::Account wake;  // archangels_wake alone
	wake.looks[3] = {"archangels_wake", pd2::appearance::Permanent};
	check("without archangels_wake the Wake cannot be equipped",
	      !upgraded->ReadPortal(host)->wake && !upgraded->WritePortal(host, PortalChoice::Wake));
	pd2::appearance::Publish(wake);
	check("an owned Wake is a per-character choice",
	      upgraded->ReadPortal(host)->wake && upgraded->WritePortal(host, PortalChoice::Wake) &&
	      upgraded->ReadPortal(host)->selected == PortalChoice::Wake &&
	      upgraded->ReadPortal(local)->selected != PortalChoice::Wake && !upgraded->WritePortal(host, 6));
	pd2::appearance::Publish(signedOut);
	upgraded.reset();
	check("canonical v13 already has a saved Wake and no Back table",
	      toV13() && !ReadPlayerStore(path));
	upgraded = OpenPlayerStore(path);
	check("canonical v13 moves to the shared table without clearing a dormant Wake",
	      upgraded && upgraded->ReadBack(host)->selected == BackChoice::None &&
	      upgraded->ReadPortal(host)->Preference() == PortalChoice::Wake);
	check("a lost Wake reads Blue, keeps its row and cannot be equipped",
	      upgraded->ReadPortal(host)->selected == PortalChoice::Blue &&
	      upgraded->ReadPortal(host)->Preference() == PortalChoice::Wake && !upgraded->WritePortal(host, PortalChoice::Wake));
	wake.looks[2] = {"angelic_wings", pd2::appearance::Permanent};
	pd2::appearance::Publish(wake);
	check("Wake and Wings equip together after the canonical migration",
	      upgraded->WriteBack(host, BackChoice::Wings) && upgraded->ReadBack(host)->selected == BackChoice::Wings &&
	      upgraded->ReadPortal(host)->selected == PortalChoice::Wake);
	check("the restored Wake shows the kept choice again",
	      upgraded->ReadPortal(host)->selected == PortalChoice::Wake && upgraded->WritePortal(host, PortalChoice::Blue));
	pd2::appearance::Publish(signedOut);
	upgraded.reset();
	const auto scalar = [&](const char* sql) {
		sqlite3* db = nullptr;
		sqlite3_stmt* stmt = nullptr;
		int value = -1;
		if (sqlite3_open(path.string().c_str(), &db) == SQLITE_OK &&
		    sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK && sqlite3_step(stmt) == SQLITE_ROW)
			value = sqlite3_column_int(stmt, 0);
		sqlite3_finalize(stmt);
		sqlite3_close(db);
		return value;
	};
	check("the shared table bounds every row without a per-look list",
	      !execute("INSERT INTO cosmetic_choice VALUES('local','x','portal',256)") &&
	      !execute("INSERT INTO cosmetic_choice VALUES('local','x','portal',-1)") &&
	      !execute("INSERT INTO cosmetic_choice VALUES('local','x','',1)") &&
	      !execute("INSERT INTO cosmetic_choice VALUES('local','x','abcdefghijklmnopqrstuvwxyz0123456',1)") &&
	      !execute("INSERT INTO cosmetic_choice VALUES('local','x','portal','blue')"));
	// A later build adds a category and new choices at this same schema; this build must open it and grant none of them.
	check("a new category and future choices need no migration",
	      execute("INSERT INTO cosmetic_choice VALUES('local','save-b','halo',7);"
	              "INSERT OR REPLACE INTO cosmetic_choice VALUES('local','save-b','portal',9),"
	              "('local','save-b','back',200),('local','save-b','footsteps',250),('local','save-b','aura',255)"));
	pd2::appearance::Account everything;
	for (size_t n = 0; n < std::size(pd2::appearance::Looks); ++n) {
		pd2::appearance::Looks[n].copy(everything.looks[n].id, pd2::appearance::MaxIdSize);
		everything.looks[n].until = pd2::appearance::Permanent;
	}
	pd2::appearance::Publish(everything);
	ChallengeGrants = ~0u;
	upgraded = OpenPlayerStore(path);
	check("unknown choices read as defaults even with every grant, and cannot be written",
	      upgraded && upgraded->ReadPortal(another)->selected == PortalChoice::Follow &&
	      upgraded->ReadPortal(another)->Preference() == PortalChoice::Follow &&
	      upgraded->ReadBack(another)->selected == BackChoice::None &&
	      upgraded->ReadFootsteps(another)->selected == FootstepsChoice::None && upgraded->ReadFootsteps(another)->stored &&
	      upgraded->ReadAura(another)->selected == AuraChoice::None && upgraded->ReadAura(another)->stored &&
	      !upgraded->WritePortal(another, 9) && !upgraded->WriteBack(another, 200) &&
	      !upgraded->WriteFootsteps(another, 250) && !upgraded->WriteAura(another, 255));
	// Exercise the first Chronicle tick, where treating an unknown row as absent would save Blue or Chronicle over it.
	const auto adoption = [](std::optional<PortalChoice> portal, int setting) {
		pd2::playtime::CosmeticChoices choices;
		choices.Update(std::nullopt, portal, std::nullopt);
		pd2::chronicle::Mirror mirror;
		return pd2::chronicle::Decide(mirror, {.choice = choices.portal, .stored = choices.portalStored,
		    .native = PortalChoice::Chronicle, .off = PortalChoice::Blue, .unlocked = true, .setting = setting}, 0).adopt;
	};
	check("Chronicle never adopts over an unknown portal choice",
	      adoption(upgraded->ReadPortal(another), 0) == -1 && adoption(upgraded->ReadPortal(another), 1) == -1);
	check("an absent row or explicit Follow still adopts the native portal",
	      adoption(upgraded->ReadPortal({"local", "never-chosen"}), 0) == PortalChoice::Blue &&
	      upgraded->WritePortal(local, PortalChoice::Follow) &&
	      adoption(upgraded->ReadPortal(local), 1) == PortalChoice::Chronicle);
	check("writing a known choice leaves the unknown category and other rows untouched",
	      upgraded->WriteBack(another, BackChoice::Wings) && upgraded->ReadBack(another)->selected == BackChoice::Wings);
	upgraded.reset();
	pd2::appearance::Publish(signedOut);
	ChallengeGrants = 0;
	check("future rows survive reopening at the same schema",
	      scalar("PRAGMA user_version") == 14 &&
	      scalar("SELECT choice FROM cosmetic_choice WHERE character_id='save-b' AND category='halo'") == 7 &&
	      scalar("SELECT choice FROM cosmetic_choice WHERE character_id='save-b' AND category='portal'") == 9 &&
	      scalar("SELECT choice FROM cosmetic_choice WHERE character_id='save-b' AND category='footsteps'") == 250 &&
	      execute("DELETE FROM cosmetic_choice WHERE character_id='save-b'"));

	check("version three fixture retains a committed LAN event",
	      toV13("DELETE FROM lan_progress WHERE profile_id='local'; DROP TABLE cosmetic_footsteps; DROP TABLE cosmetic_portal; DROP TABLE cosmetic_notice; DROP TABLE cosmetic_aura; DROP TABLE progress_mode; DROP TABLE character_time; PRAGMA user_version=3;"));
	auto migratedV3 = OpenPlayerStore(path);
	check("version four migration retains committed LAN progress",
	      migratedV3 && migratedV3->ReadLanTotal(firstGuest, counter) == 4 &&
	      migratedV3->ReadLanTotal(firstGuest, clock) == 11 &&
	      migratedV3->ReadAccountTotals(ProgressMode::Hardcore)->combat[1] == 12);
	migratedV3.reset();
	check("version two fixture retains an enrolled character and its preference",
	      toV13("DROP TABLE cosmetic_footsteps; DROP TABLE cosmetic_portal; DROP TABLE cosmetic_notice; DROP TABLE cosmetic_aura; DROP TABLE progress_mode; DROP TABLE character_time; DROP TABLE lan_progress; DROP TABLE lan_event; PRAGMA user_version=2;"));
	auto migrated = OpenPlayerStore(path);
	check("version two migration keeps the identity and backs up the old schema",
	      migrated && migrated->ResolveIdentity("Example", "known", &digest, owner, id) == ManagedIdentity::Verified &&
	      migrated->ReadHome(local) == 5 && migrated->ReadLanTotal(firstGuest, counter) == 0);
	sqlite3* older = nullptr;
	sqlite3_stmt* version = nullptr;
	check("pre-migration backup still has schema two",
	      sqlite3_open_v2(backup.string().c_str(), &older, SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK &&
	      sqlite3_prepare_v2(older, "PRAGMA user_version", -1, &version, nullptr) == SQLITE_OK &&
	      sqlite3_step(version) == SQLITE_ROW && sqlite3_column_int(version, 0) == 2);
	sqlite3_finalize(version);
	sqlite3_close(older);
	migrated.reset();
	fs::remove_all(root);
	return failures == 0 ? 0 : 1;
}
