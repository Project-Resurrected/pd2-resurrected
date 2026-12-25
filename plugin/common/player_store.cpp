#include "player_store.h"
#include "account_appearance.h"
#include "player_identity_sql.h"

#include <sqlite3.h>

#include <cstring>
#include <ctime>
#include <iterator>
#include <utility>
#include <string>

namespace pd2::persistence {
namespace {

constexpr int ApplicationId = 0x50443252;  // PD2R
// Each entry upgrades the preceding version inside the same transaction as user_version.
constexpr const char* Migrations[] = {
    "CREATE TABLE account (id TEXT PRIMARY KEY) STRICT, WITHOUT ROWID;"
    "CREATE TABLE character (account_id TEXT NOT NULL REFERENCES account(id),"
    "id TEXT NOT NULL, home_act INTEGER NOT NULL CHECK(home_act BETWEEN 0 AND 5),"
    "PRIMARY KEY(account_id, id)) STRICT, WITHOUT ROWID;",
    PlayerIdentityMigration,
    LanProgressMigration,
    CharacterTimeMigration,
    AccountStatsMigration,
    "CREATE TABLE cosmetic_aura (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
    "choice INTEGER NOT NULL CHECK(choice IN (0,4,6,8)),"
    "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;",
    "CREATE TABLE cosmetic_portal (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
    "choice INTEGER NOT NULL CHECK(choice IN (0,2)),"
    "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;"
    "CREATE TABLE cosmetic_notice (reward TEXT PRIMARY KEY) STRICT, WITHOUT ROWID;",
    // Backlight None (1) and the Chronicle backlight (2); the Chronicle (1) and blue (3) portals. Rows keep their values.
    "CREATE TABLE cosmetic_aura_v8 (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
    "choice INTEGER NOT NULL CHECK(choice IN (0,1,2,4,6,8)),"
    "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;"
    "INSERT INTO cosmetic_aura_v8 SELECT * FROM cosmetic_aura; DROP TABLE cosmetic_aura;"
    "ALTER TABLE cosmetic_aura_v8 RENAME TO cosmetic_aura;"
    "CREATE TABLE cosmetic_portal_v8 (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
    "choice INTEGER NOT NULL CHECK(choice IN (0,1,2,3)),"
    "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;"
    "INSERT INTO cosmetic_portal_v8 SELECT * FROM cosmetic_portal; DROP TABLE cosmetic_portal;"
    "ALTER TABLE cosmetic_portal_v8 RENAME TO cosmetic_portal;",
    // Footsteps: None (1) or the Chronicle footsteps (2)
    "CREATE TABLE cosmetic_footsteps (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
    "choice INTEGER NOT NULL CHECK(choice IN (1,2)),"
    "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;",
    // Saved choice 3 stays Blue. Black Invader uses 4 regardless of its rendering index.
    "CREATE TABLE cosmetic_portal_v10 (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
    "choice INTEGER NOT NULL CHECK(choice IN (0,1,2,3,4)),"
    "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;"
    "INSERT INTO cosmetic_portal_v10 SELECT * FROM cosmetic_portal; DROP TABLE cosmetic_portal;"
    "ALTER TABLE cosmetic_portal_v10 RENAME TO cosmetic_portal;",
    // Genesis is a third preference. Its account grant belongs to the launcher.
    "CREATE TABLE cosmetic_footsteps_v11 (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
    "choice INTEGER NOT NULL CHECK(choice IN (1,2,3)),"
    "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;"
    "INSERT INTO cosmetic_footsteps_v11 SELECT * FROM cosmetic_footsteps; DROP TABLE cosmetic_footsteps;"
    "ALTER TABLE cosmetic_footsteps_v11 RENAME TO cosmetic_footsteps;",
    // Angelic Footprints (4), its own account look
    "CREATE TABLE cosmetic_footsteps_v12 (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
    "choice INTEGER NOT NULL CHECK(choice IN (1,2,3,4)),"
    "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;"
    "INSERT INTO cosmetic_footsteps_v12 SELECT * FROM cosmetic_footsteps; DROP TABLE cosmetic_footsteps;"
    "ALTER TABLE cosmetic_footsteps_v12 RENAME TO cosmetic_footsteps;",
    // Archangel's Wake is portal choice 5. Its account ownership belongs to the launcher.
    "CREATE TABLE cosmetic_portal_wake (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
    "choice INTEGER NOT NULL CHECK(choice IN (0,1,2,3,4,5)),"
    "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;"
    "INSERT INTO cosmetic_portal_wake SELECT * FROM cosmetic_portal; DROP TABLE cosmetic_portal;"
    "ALTER TABLE cosmetic_portal_wake RENAME TO cosmetic_portal;",
    // One row per character and category. The store validates each choice in code, so a new look or category needs
    // no migration. Rows copy verbatim, including defaults and dormant or retired choices.
    "CREATE TABLE cosmetic_choice (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
    "category TEXT NOT NULL CHECK(length(category) BETWEEN 1 AND 32),"
    "choice INTEGER NOT NULL CHECK(choice BETWEEN 0 AND 255),"
    "PRIMARY KEY(account_id,character_id,category)) STRICT, WITHOUT ROWID;"
    "INSERT INTO cosmetic_choice SELECT account_id,character_id,'aura',choice FROM cosmetic_aura;"
    "INSERT INTO cosmetic_choice SELECT account_id,character_id,'portal',choice FROM cosmetic_portal;"
    "INSERT INTO cosmetic_choice SELECT account_id,character_id,'footsteps',choice FROM cosmetic_footsteps;"
    "DROP TABLE cosmetic_aura; DROP TABLE cosmetic_portal; DROP TABLE cosmetic_footsteps;",
};
constexpr int SchemaVersion = static_cast<int>(std::size(Migrations));
// Stable category keys in cosmetic_choice. Never rename or reuse one.
constexpr const char *AuraCategory = "aura", *PortalCategory = "portal", *FootstepsCategory = "footsteps",
                     *BackCategory = "back";
// An unreleased Wings preview stamped 13 with this table and the schema 12 portal constraint.
constexpr const char* PreviewBack =
    "CREATE TABLE cosmetic_back (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
    "choice INTEGER NOT NULL CHECK(choice IN (1,2)),"
    "PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID;";

// The footsteps the account owns now. Read on every use, so a look that lapses hides without rewriting a choice.
auto OwnedFootsteps() noexcept -> FootstepsChoice {
	const auto now = std::time(nullptr);
	return {.genesis = appearance::Owns(appearance::GenesisFootsteps, now),
	        .angelic = appearance::Owns(appearance::AngelicFootprints, now)};
}

auto OwnedBack() noexcept -> BackChoice {
	return {.wings = appearance::Owns(appearance::AngelicWings, std::time(nullptr))};
}

using Db = std::unique_ptr<sqlite3, decltype(&sqlite3_close)>;
using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;

auto Connect(const std::filesystem::path& path, int flags) -> Db {
	const auto utf8 = path.u8string();
	sqlite3* db = nullptr;
	const int result = sqlite3_open_v2(reinterpret_cast<const char*>(utf8.c_str()), &db, flags, nullptr);
	Db connection(db, sqlite3_close);
	if (result != SQLITE_OK) {
		connection.reset();
	}
	return connection;
}

auto Exec(sqlite3* db, const char* sql) noexcept -> bool {
	return sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
}

auto Prepare(sqlite3* db, const char* sql) noexcept -> Statement {
	sqlite3_stmt* stmt = nullptr;
	sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
	return Statement(stmt, sqlite3_finalize);
}

auto Integer(sqlite3* db, const char* sql) noexcept -> int {
	auto stmt = Prepare(db, sql);
	return stmt && sqlite3_step(stmt.get()) == SQLITE_ROW ? sqlite3_column_int(stmt.get(), 0) : -1;
}

auto Bind(sqlite3_stmt* stmt, int index, std::string_view key) noexcept -> bool {
	return !key.empty() && key.size() <= 128 &&
	       sqlite3_bind_text(stmt, index, key.data(), static_cast<int>(key.size()), SQLITE_STATIC) == SQLITE_OK;
}

auto Healthy(sqlite3* db) noexcept -> bool {
	auto stmt = Prepare(db, "PRAGMA quick_check(1)");
	if (!stmt || sqlite3_step(stmt.get()) != SQLITE_ROW) {
		return false;
	}
	const auto* result = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 0));
	return result != nullptr && std::string_view(result) == "ok" && sqlite3_step(stmt.get()) == SQLITE_DONE;
}

auto Snapshot(sqlite3* source, std::filesystem::path path) -> bool {
	if (!Healthy(source)) {
		return false;
	}
	path += ".backup";
	auto target = Connect(path, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE);
	if (!target) {
		return false;
	}
	// The backup API replaces the snapshot in one destination transaction.
	auto* backup = sqlite3_backup_init(target.get(), "main", source, "main");
	if (backup == nullptr) {
		return false;
	}
	const int copied = sqlite3_backup_step(backup, -1);
	return sqlite3_backup_finish(backup) == SQLITE_OK && copied == SQLITE_DONE;
}

class Transaction {
public:
	explicit Transaction(sqlite3* db) noexcept : db_(Exec(db, "BEGIN IMMEDIATE") ? db : nullptr) {}
	~Transaction() { if (db_ != nullptr) Exec(db_, "ROLLBACK"); }
	explicit operator bool() const noexcept { return db_ != nullptr; }

	auto Commit() noexcept -> bool {
		if (!Exec(db_, "COMMIT")) {
			return false;
		}
		db_ = nullptr;
		return true;
	}

private:
	sqlite3* db_;
};

auto Current(sqlite3* db) noexcept -> bool;

class SqlitePlayerStore final : public PlayerStore {
public:
	explicit SqlitePlayerStore(Db db) : db_(std::move(db)) {}

	auto ResolveIdentity(std::string_view locator, std::string_view key, const std::array<uint8_t, 32>* digest,
	                     char (&account)[37], char (&character)[80], ProgressMode* mode) noexcept -> ManagedIdentity override {
		auto stmt = Prepare(db_.get(),
		    "SELECT c.profile_id,c.id,r.d2s_sha, EXISTS(SELECT 1 FROM identity_publish "
		    "WHERE destination=?1 COLLATE NOCASE OR source=?1 COLLATE NOCASE), c.file_key, substr(r.d2s,1,21) "
		    "FROM (SELECT ?1 AS name) LEFT JOIN identity_character c ON c.locator=name "
		    "LEFT JOIN identity_revision r ON r.id=c.current_revision");
		if (!stmt || !Bind(stmt.get(), 1, locator)) return ManagedIdentity::Unverified;
		const int result = sqlite3_step(stmt.get());
		if (result == SQLITE_ROW && !sqlite3_column_int(stmt.get(), 3) && sqlite3_column_type(stmt.get(), 0) == SQLITE_NULL) {
			return ManagedIdentity::Unmanaged;
		}
		if (result != SQLITE_ROW || !digest || sqlite3_column_int(stmt.get(), 3) ||
		    sqlite3_column_bytes(stmt.get(), 2) != 32 ||
		    std::memcmp(sqlite3_column_blob(stmt.get(), 2), digest->data(), digest->size()) != 0) {
			return ManagedIdentity::Unverified;
		}
		const auto* fileKey = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 4));
		if (!fileKey || fileKey != key) return ManagedIdentity::Unverified;
		const auto* owner = sqlite3_column_text(stmt.get(), 0);
		const auto* id = sqlite3_column_text(stmt.get(), 1);
		if (!owner || !id || sqlite3_column_bytes(stmt.get(), 0) != 36 || sqlite3_column_bytes(stmt.get(), 1) != 36) {
			return ManagedIdentity::Unverified;
		}
		std::memcpy(account, owner, 36);
		std::memcpy(character, id, 36);
		account[36] = character[36] = '\0';
		if (mode) {
			const auto* header = static_cast<const uint8_t*>(sqlite3_column_blob(stmt.get(), 5));
			*mode = header ? ModeFromSave({header, static_cast<size_t>(sqlite3_column_bytes(stmt.get(), 5))})
						   : ProgressMode::Unknown;
		}
		return ManagedIdentity::Verified;
	}

	auto ReadCombatTotals(CharacterKey key) noexcept -> std::optional<CombatTotals> override {
		auto stmt = Prepare(db_.get(), "SELECT counter,sum(amount) FROM lan_progress "
		                               "WHERE profile_id=?1 AND character_id=?2 AND counter BETWEEN 1 AND ?3 "
		                               "GROUP BY counter");
		CombatTotals totals {};
		if (!stmt || !Bind(stmt.get(), 1, key.account) || !Bind(stmt.get(), 2, key.character) ||
		    sqlite3_bind_int(stmt.get(), 3, static_cast<int>(LanCounter::PlayerKills)) != SQLITE_OK) return std::nullopt;
		int result;
		while ((result = sqlite3_step(stmt.get())) == SQLITE_ROW) {
			totals[static_cast<size_t>(sqlite3_column_int(stmt.get(), 0))] = sqlite3_column_int64(stmt.get(), 1);
		}
		if (result != SQLITE_DONE) return std::nullopt;
		return totals;
	}

	auto ReadAccountTotals(ProgressMode mode, const ProgressSession& session) noexcept -> std::optional<AccountTotals> override {
		if (mode == ProgressMode::Unknown) return std::nullopt;
		auto stmt = Prepare(db_.get(),
			"SELECT p.counter,sum(p.amount),coalesce(sum(CASE WHEN p.session=?2 THEN p.amount END),0) "
			"FROM progress_mode m JOIN lan_progress p USING(profile_id,character_id) "
			"WHERE (m.profile_id='local' OR m.profile_id=(SELECT id FROM identity_profile WHERE slot=1)) "
			"AND m.mode=?1 AND (p.counter BETWEEN 1 AND ?3 OR p.counter=?4) GROUP BY p.counter");
		if (!stmt || sqlite3_bind_int(stmt.get(), 1, static_cast<int>(mode)) != SQLITE_OK ||
			sqlite3_bind_blob(stmt.get(), 2, session.data(), static_cast<int>(session.size()), SQLITE_STATIC) != SQLITE_OK ||
			sqlite3_bind_int(stmt.get(), 3, static_cast<int>(LanCounter::PlayerKills)) != SQLITE_OK ||
			sqlite3_bind_int(stmt.get(), 4, static_cast<int>(LanCounter::PlaytimeSeconds)) != SQLITE_OK) return std::nullopt;
		AccountTotals totals {};
		int result;
		while ((result = sqlite3_step(stmt.get())) == SQLITE_ROW) {
			const auto counter = sqlite3_column_int(stmt.get(), 0);
			if (counter == static_cast<int>(LanCounter::PlaytimeSeconds)) {
				totals.playedSeconds = sqlite3_column_int64(stmt.get(), 1);
				totals.sessionSeconds = sqlite3_column_int64(stmt.get(), 2);
			} else {
				totals.combat[static_cast<size_t>(counter)] = sqlite3_column_int64(stmt.get(), 1);
			}
		}
		return result == SQLITE_DONE ? std::optional(totals) : std::nullopt;
	}

	auto ReadLanTotal(CharacterKey key, LanCounter counter) noexcept -> std::optional<int64_t> override {
		auto stmt = Prepare(db_.get(), key.character.empty()
		    ? "SELECT coalesce(sum(amount),0) FROM lan_progress WHERE profile_id=?1 AND counter=?2"
		    : "SELECT coalesce(sum(amount),0) FROM lan_progress WHERE profile_id=?1 AND counter=?2 AND character_id=?3");
		if (!stmt || !Bind(stmt.get(), 1, key.account) ||
		    sqlite3_bind_int(stmt.get(), 2, static_cast<int>(counter)) != SQLITE_OK ||
		    (!key.character.empty() && !Bind(stmt.get(), 3, key.character)) || sqlite3_step(stmt.get()) != SQLITE_ROW) {
			return std::nullopt;
		}
		return sqlite3_column_int64(stmt.get(), 0);
	}

	auto ReadTimes(CharacterKey key, const ProgressSession& session) noexcept -> std::optional<StoredTimes> override {
		auto stmt = Prepare(db_.get(),
		    "SELECT coalesce(sum(amount),0), coalesce((SELECT created_unix_seconds FROM character_time "
		    "WHERE account_id=?1 AND character_id=?2),0), coalesce(sum(CASE WHEN session=?4 THEN amount END),0) "
		    "FROM lan_progress WHERE profile_id=?1 AND character_id=?2 AND counter=?3");
		if (!stmt || !Bind(stmt.get(), 1, key.account) || !Bind(stmt.get(), 2, key.character) ||
		    sqlite3_bind_int(stmt.get(), 3, static_cast<int>(LanCounter::PlaytimeSeconds)) != SQLITE_OK ||
		    sqlite3_bind_blob(stmt.get(), 4, session.data(), static_cast<int>(session.size()), SQLITE_STATIC) != SQLITE_OK ||
		    sqlite3_step(stmt.get()) != SQLITE_ROW) return std::nullopt;
		return StoredTimes {sqlite3_column_int64(stmt.get(), 0), sqlite3_column_int64(stmt.get(), 1),
		                    sqlite3_column_int64(stmt.get(), 2)};
	}

	auto WriteLanEvents(std::span<const LanEvent> events) noexcept -> LanWriteResult override {
		const auto failure = [&]() noexcept {
			const auto error = sqlite3_errcode(db_.get());
			return error == SQLITE_BUSY || error == SQLITE_LOCKED ? LanWriteResult::Retry : LanWriteResult::Failed;
		};
		Transaction transaction(db_.get());
		if (!transaction || !Current(db_.get())) return failure();
		auto insert = Prepare(db_.get(),
		    "INSERT INTO lan_event(session,counter,event) VALUES(?1,?2,?3) "
		    "ON CONFLICT(session,counter,event) DO NOTHING");
		auto total = Prepare(db_.get(),
		    "INSERT INTO lan_progress VALUES(?1,?2,?3,?4,?5,?6) "
		    "ON CONFLICT(profile_id,character_id,session,counter) DO UPDATE SET "
		    "amount=lan_progress.amount+excluded.amount,revision=excluded.revision "
		    "WHERE lan_progress.revision IS NOT NULL");
		auto local = Prepare(db_.get(), "SELECT EXISTS(SELECT 1 FROM identity_profile WHERE id=?1)");
		auto creation = Prepare(db_.get(),
		    "INSERT INTO character_time VALUES(?1,?2,?3) ON CONFLICT(account_id,character_id) "
		    "DO UPDATE SET created_unix_seconds=excluded.created_unix_seconds "
		    "WHERE character_time.created_unix_seconds=0 AND excluded.created_unix_seconds>0");
		auto mode = Prepare(db_.get(),
			"INSERT INTO progress_mode VALUES(?1,?2,?3) ON CONFLICT(profile_id,character_id) "
			"DO UPDATE SET mode=excluded.mode WHERE progress_mode.mode=excluded.mode");
		if (!insert || !total || !local || !creation || !mode) return failure();
		for (const auto& event : events) {
			const auto counter = static_cast<int>(event.counter);
			const auto bindSession = [&](sqlite3_stmt* stmt, int index) noexcept {
				return sqlite3_bind_blob(stmt, index, event.session.data(),
				                         static_cast<int>(event.session.size()), SQLITE_TRANSIENT) == SQLITE_OK;
			};
			const bool unmanaged = event.character.account == "local" && !event.guest;
			if ((!unmanaged && (event.character.account.size() != 36 || event.character.character.size() != 36)) ||
			    event.character.character.empty() || event.character.character.size() > 79 ||
			    event.session == ProgressSession{} || (!event.amount && !event.createdUnixSeconds) || counter == 0 ||
			    (event.createdUnixSeconds && (event.counter != LanCounter::PlaytimeSeconds || *event.createdUnixSeconds < 0)) ||
			    !Bind(local.get(), 1, event.character.account) || sqlite3_step(local.get()) != SQLITE_ROW) return failure();
			const bool isLocal = unmanaged || sqlite3_column_int(local.get(), 0) != 0;
			sqlite3_reset(local.get());
			sqlite3_clear_bindings(local.get());
			if (isLocal == event.guest) continue;  // A clone cannot contribute guest progress to the host profile.
			if (event.mode != ProgressMode::Unknown) {
				if (!Bind(mode.get(), 1, event.character.account) || !Bind(mode.get(), 2, event.character.character) ||
					sqlite3_bind_int(mode.get(), 3, static_cast<int>(event.mode)) != SQLITE_OK ||
					sqlite3_step(mode.get()) != SQLITE_DONE || sqlite3_changes(db_.get()) != 1) return failure();
				sqlite3_reset(mode.get());
			}
			if (event.createdUnixSeconds) {
				if (!Bind(creation.get(), 1, event.character.account) || !Bind(creation.get(), 2, event.character.character) ||
				    sqlite3_bind_int64(creation.get(), 3, *event.createdUnixSeconds) != SQLITE_OK ||
				    sqlite3_step(creation.get()) != SQLITE_DONE) return failure();
				sqlite3_reset(creation.get());
			}
			if (!event.amount) continue;
			if (!bindSession(insert.get(), 1) || sqlite3_bind_int(insert.get(), 2, counter) != SQLITE_OK ||
			    sqlite3_bind_int64(insert.get(), 3, event.eventId) != SQLITE_OK ||
			    sqlite3_step(insert.get()) != SQLITE_DONE) return failure();
			const bool fresh = sqlite3_changes(db_.get()) == 1;
			sqlite3_reset(insert.get());
			if (!fresh) continue;
			if (!Bind(total.get(), 1, event.character.account) || !Bind(total.get(), 2, event.character.character) ||
			    !bindSession(total.get(), 3) || sqlite3_bind_int(total.get(), 4, counter) != SQLITE_OK ||
			    sqlite3_bind_int64(total.get(), 5, event.amount) != SQLITE_OK ||
			    sqlite3_bind_int64(total.get(), 6, sqlite3_last_insert_rowid(db_.get())) != SQLITE_OK ||
			    sqlite3_step(total.get()) != SQLITE_DONE || sqlite3_changes(db_.get()) != 1) return failure();
			sqlite3_reset(total.get());
			sqlite3_clear_bindings(total.get());
		}
		return transaction.Commit() ? LanWriteResult::Committed : failure();
	}

	auto ReadAura(CharacterKey key) noexcept -> std::optional<AuraChoice> override {
		// Offline file keys and this profile's UUID share rewards, including retired characters.
		// Require the corresponding solo total in the same session. Never combine partial records.
		auto stmt = Prepare(db_.get(),
		    "SELECT (SELECT choice FROM cosmetic_choice WHERE account_id=?1 AND character_id=?2 AND category='aura'),"
		    "coalesce(sum(DISTINCT (1 << t.counter)),0) FROM lan_progress t "
		    "JOIN lan_progress s USING(profile_id,character_id,session) "
		    "WHERE t.counter IN (4,6,8) AND s.counter=t.counter-1 AND s.amount>=t.amount "
		    "AND (t.profile_id='local' OR t.profile_id=(SELECT id FROM identity_profile WHERE slot=1))");
		if (!stmt || !Bind(stmt.get(), 1, key.account) || !Bind(stmt.get(), 2, key.character) ||
		    sqlite3_step(stmt.get()) != SQLITE_ROW) return std::nullopt;
		AuraChoice aura {AuraChoice::None, sqlite3_column_int(stmt.get(), 1) | static_cast<int>(ChallengeGrants & AuraGrants),
		                 sqlite3_column_type(stmt.get(), 0) != SQLITE_NULL};
		if (aura.stored && aura.Allows(sqlite3_column_int(stmt.get(), 0))) aura.selected = sqlite3_column_int(stmt.get(), 0);
		return aura;
	}

	auto WriteAura(CharacterKey key, int choice) noexcept -> bool override {
		Transaction transaction(db_.get());
		if (!transaction || !Current(db_.get())) return false;
		const auto aura = ReadAura(key);
		return aura && aura->Allows(choice) && WriteChoice(transaction, key, AuraCategory, choice);
	}

	auto ReadPortal(CharacterKey key) noexcept -> std::optional<PortalChoice> override {
		const auto stored = ReadChoice(key, PortalCategory);
		if (!stored) return std::nullopt;
		PortalChoice portal {.invader = (ChallengeGrants & InvaderGrant) != 0,
		                     .wake = appearance::Owns(appearance::ArchangelsWake, std::time(nullptr))};
		if (*stored == Unset) return portal;
		portal.stored = *stored != PortalChoice::Follow;
		if (portal.Allows(*stored)) portal.selected = *stored;
		else if (*stored == PortalChoice::Wake) {
			portal.selected = PortalChoice::Blue;
			portal.dormantWake = true;
		}
		return portal;
	}

	auto WritePortal(CharacterKey key, int choice) noexcept -> bool override {
		Transaction transaction(db_.get());
		if (!transaction || !Current(db_.get())) return false;
		const auto portal = ReadPortal(key);
		return portal && portal->Allows(choice) && WriteChoice(transaction, key, PortalCategory, choice);
	}

	auto ReadFootsteps(CharacterKey key) noexcept -> std::optional<FootstepsChoice> override {
		const auto stored = ReadChoice(key, FootstepsCategory);
		if (!stored) return std::nullopt;
		FootstepsChoice footsteps = OwnedFootsteps();
		footsteps.stored = *stored != Unset;
		if (footsteps.Allows(*stored)) footsteps.selected = *stored;
		return footsteps;
	}

	auto WriteFootsteps(CharacterKey key, int choice) noexcept -> bool override {
		if (!OwnedFootsteps().Allows(choice)) return false;
		Transaction transaction(db_.get());
		return transaction && Current(db_.get()) && WriteChoice(transaction, key, FootstepsCategory, choice);
	}

	auto ReadBack(CharacterKey key) noexcept -> std::optional<BackChoice> override {
		const auto stored = ReadChoice(key, BackCategory);
		if (!stored) return std::nullopt;
		BackChoice back = OwnedBack();
		if (back.Allows(*stored)) back.selected = *stored;
		return back;
	}

	auto WriteBack(CharacterKey key, int choice) noexcept -> bool override {
		if (!OwnedBack().Allows(choice)) return false;
		Transaction transaction(db_.get());
		return transaction && Current(db_.get()) && WriteChoice(transaction, key, BackCategory, choice);
	}

	auto ReadHome(CharacterKey key) noexcept -> std::optional<int> override {
		auto stmt = Prepare(db_.get(), "SELECT home_act FROM character WHERE account_id=?1 AND id=?2");
		if (!stmt || !Bind(stmt.get(), 1, key.account) || !Bind(stmt.get(), 2, key.character)) {
			return std::nullopt;
		}
		const int result = sqlite3_step(stmt.get());
		if (result == SQLITE_DONE) {
			return 0;
		}
		if (result != SQLITE_ROW || sqlite3_column_type(stmt.get(), 0) != SQLITE_INTEGER) {
			return std::nullopt;
		}
		const int act = sqlite3_column_int(stmt.get(), 0);
		return act >= 0 && act <= 5 ? std::optional{act} : std::nullopt;
	}

	auto WriteHome(CharacterKey key, int act, HomeAuthorization authorize,
	               const void* request) noexcept -> bool override {
		if (act < 0 || act > 5) {
			return false;
		}
		Transaction transaction(db_.get());
		if (!transaction || !Current(db_.get()) || (authorize && !authorize(request))) {
			return false;
		}
		auto account = Prepare(db_.get(), "INSERT INTO account(id) VALUES(?1) ON CONFLICT(id) DO NOTHING");
		if (!account || !Bind(account.get(), 1, key.account) || sqlite3_step(account.get()) != SQLITE_DONE) {
			return false;
		}
		auto character = Prepare(db_.get(),
		                         "INSERT INTO character(account_id,id,home_act) VALUES(?1,?2,?3)"
		                         "ON CONFLICT(account_id,id) DO UPDATE SET home_act=excluded.home_act");
		return character && Bind(character.get(), 1, key.account) && Bind(character.get(), 2, key.character) &&
		       sqlite3_bind_int(character.get(), 3, act) == SQLITE_OK && sqlite3_step(character.get()) == SQLITE_DONE &&
		       transaction.Commit();
	}

private:
	static constexpr int Unset = -1;  // no row; stored choices are 0 to 255

	// The stored choice or Unset; nullopt when the query fails. Callers decide what a choice grants.
	auto ReadChoice(CharacterKey key, const char* category) noexcept -> std::optional<int> {
		auto stmt = Prepare(db_.get(),
		    "SELECT choice FROM cosmetic_choice WHERE account_id=?1 AND character_id=?2 AND category=?3");
		if (!stmt || !Bind(stmt.get(), 1, key.account) || !Bind(stmt.get(), 2, key.character) ||
		    !Bind(stmt.get(), 3, category)) return std::nullopt;
		const int step = sqlite3_step(stmt.get());
		if (step == SQLITE_DONE) return Unset;
		if (step != SQLITE_ROW) return std::nullopt;
		return sqlite3_column_int(stmt.get(), 0);
	}

	// Callers validate the choice and hold the transaction on the current schema.
	auto WriteChoice(Transaction& transaction, CharacterKey key, const char* category, int choice) noexcept -> bool {
		auto stmt = Prepare(db_.get(), "INSERT INTO cosmetic_choice VALUES(?1,?2,?3,?4) "
		    "ON CONFLICT(account_id,character_id,category) DO UPDATE SET choice=excluded.choice");
		return stmt && Bind(stmt.get(), 1, key.account) && Bind(stmt.get(), 2, key.character) &&
		       Bind(stmt.get(), 3, category) && sqlite3_bind_int(stmt.get(), 4, choice) == SQLITE_OK &&
		       sqlite3_step(stmt.get()) == SQLITE_DONE && transaction.Commit();
	}

	Db db_;
};

// Two builds wrote version 13. Match their actual table definitions before taking a backup, and return what the
// preview's Back table needs after the shared migration. SQLite quotes a renamed table's name and omits the final
// semicolon in sqlite_schema.
auto UpgradeFrom13(sqlite3* db) -> const char* {
	auto stmt = Prepare(db, "SELECT sql, (SELECT sql || ';' FROM sqlite_schema WHERE name='cosmetic_back')"
	                        " FROM sqlite_schema WHERE type='table' AND name='cosmetic_portal'");
	if (!stmt || sqlite3_step(stmt.get()) != SQLITE_ROW) return nullptr;
	const auto* portal = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 0));
	const auto* back = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 1));
	if (!portal || (back && std::string_view(back) != PreviewBack)) return nullptr;
	const auto expected = std::string("CREATE TABLE \"cosmetic_portal\" (account_id TEXT NOT NULL, character_id TEXT NOT NULL,"
	                                  "choice INTEGER NOT NULL CHECK(choice IN (0,1,2,3,4") +
	                      (back ? "" : ",5") + ")),PRIMARY KEY(account_id,character_id)) STRICT, WITHOUT ROWID";
	if (portal != expected) return nullptr;
	return back ? "INSERT INTO cosmetic_choice SELECT account_id,character_id,'back',choice FROM cosmetic_back;"
	              "DROP TABLE cosmetic_back;" : "";
}

auto Current(sqlite3* db) noexcept -> bool {
	return Integer(db, "PRAGMA application_id") == ApplicationId &&
	       Integer(db, "PRAGMA user_version") == SchemaVersion;
}

}  // namespace

auto OpenPlayerStore(const std::filesystem::path& path) -> std::unique_ptr<PlayerStore> {
	auto db = Connect(path, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE);
	if (!db || sqlite3_busy_timeout(db.get(), 1000) != SQLITE_OK ||
	    !Exec(db.get(), "PRAGMA foreign_keys=ON; PRAGMA trusted_schema=OFF; PRAGMA synchronous=FULL")) {
		return nullptr;
	}
	if (Current(db.get())) {
		return Healthy(db.get()) ? std::make_unique<SqlitePlayerStore>(std::move(db)) : nullptr;
	}
	{
		Transaction transaction(db.get());
		if (!transaction) {
			return nullptr;
		}
		const int version = Integer(db.get(), "PRAGMA user_version");
		const int app = Integer(db.get(), "PRAGMA application_id");
		const bool empty = version == 0 && app == 0 && Integer(db.get(), "SELECT count(*) FROM sqlite_schema") == 0;
		if (!empty && (app != ApplicationId || version < 1 || version > SchemaVersion)) {
			return nullptr;
		}
		const auto* preview13 = version == 13 ? UpgradeFrom13(db.get()) : "";
		if (!preview13) return nullptr;
		if (version > 0 && version < SchemaVersion) {
			// The migration connection holds the writer reservation. A separate reader can
			// snapshot the last committed schema without allowing another writer in between.
			auto source = Connect(path, SQLITE_OPEN_READONLY);
			if (!source || !Snapshot(source.get(), path)) {
				return nullptr;
			}
		}
		for (int index = version; index < SchemaVersion; ++index) {
			if (!Exec(db.get(), Migrations[index]) || (index == 13 && !Exec(db.get(), preview13))) {
				return nullptr;
			}
		}
		const auto stamp = "PRAGMA application_id=" + std::to_string(ApplicationId) +
		                   "; PRAGMA user_version=" + std::to_string(SchemaVersion);
		if (!Exec(db.get(), stamp.c_str()) || !transaction.Commit()) {
			return nullptr;
		}
	}
	return std::make_unique<SqlitePlayerStore>(std::move(db));
}

auto ReadPlayerStore(const std::filesystem::path& path) -> std::unique_ptr<PlayerStore> {
	auto db = Connect(path, SQLITE_OPEN_READONLY);
	if (!db || sqlite3_busy_timeout(db.get(), 30) != SQLITE_OK ||
	    !Exec(db.get(), "PRAGMA trusted_schema=OFF") || !Current(db.get())) {
		return nullptr;
	}
	return std::make_unique<SqlitePlayerStore>(std::move(db));
}

auto BackupPlayerStore(const std::filesystem::path& path) -> bool {
	auto db = Connect(path, SQLITE_OPEN_READONLY);
	return db && Current(db.get()) && Snapshot(db.get(), path);
}

}  // namespace pd2::persistence
