from contextlib import closing
import re
import sqlite3
import os
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import player_identity as identity


def pair(marker, *, hardcore=False):
    save = bytearray(struct.pack("<4I", 0xAA55AA55, 0x44520006, 21, 0) + bytes([marker, 0, 0, 0, 4 if hardcore else 0]))
    checksum = 0
    for byte in save:
        checksum = (((checksum << 1) | (checksum >> 31)) + byte) & 0xFFFFFFFF
    struct.pack_into("<I", save, 12, checksum)
    body = bytes(8) + struct.pack("<II", checksum, len(save)) + identity.digest(save)
    side = struct.pack("<4sHHI", b"D2RL", 2, 44, len(body)) + identity.digest(body) + body
    return bytes(save), side


def seed(root):
    with closing(sqlite3.connect(root / "pd2r-player.sqlite3")) as db:
        db.executescript(
            f"PRAGMA application_id={identity.APP_ID}; PRAGMA user_version={identity.SCHEMA};"
            + "CREATE TABLE account(id TEXT PRIMARY KEY);"
            "CREATE TABLE cosmetic_portal(account_id TEXT, character_id TEXT, choice INTEGER, PRIMARY KEY(account_id,character_id));"
            "CREATE TABLE cosmetic_aura(account_id TEXT, character_id TEXT, choice INTEGER, PRIMARY KEY(account_id,character_id));"
            "CREATE TABLE cosmetic_footsteps(account_id TEXT, character_id TEXT, choice INTEGER, PRIMARY KEY(account_id,character_id));"
            "CREATE TABLE cosmetic_back(account_id TEXT, character_id TEXT, choice INTEGER, PRIMARY KEY(account_id,character_id));"
            "CREATE TABLE character(account_id TEXT, id TEXT, home_act INTEGER, PRIMARY KEY(account_id,id));"
            + (Path(__file__).resolve().parents[2] / "plugin/common/player_identity.sql").read_text()
            + (Path(__file__).resolve().parents[2] / "plugin/common/lan_progress.sql").read_text()
            + (Path(__file__).resolve().parents[2] / "plugin/common/character_time.sql").read_text()
            + (Path(__file__).resolve().parents[2] / "plugin/common/account_stats.sql").read_text()
        )


class IdentityChecks(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        seed(self.root)
        self.put("First", pair(1))

    def put(self, name, values):
        for ext, value in zip(identity.EXTENSIONS, values):
            (self.root / (name + ext)).write_bytes(value)

    def test_same_bytes_can_belong_to_different_profiles_and_copies(self):
        with identity.database(self.root) as db:
            profile, original = identity.enroll(db, self.root, "First")
            copy, _ = identity.manage(db, self.root, "copy", original, "Second")
            self.assertNotEqual(copy, original)
            self.assertEqual(identity.selected(db, self.root, copy)[2], identity.selected(db, self.root, original)[2])
        with tempfile.TemporaryDirectory() as second:
            root = Path(second)
            seed(root)
            for ext, value in zip(identity.EXTENSIONS, pair(1)):
                (root / ("First" + ext)).write_bytes(value)
            with identity.database(root) as db:
                owner, character = identity.enroll(db, root, "First")
                self.assertNotEqual((owner, character), (profile, original))

    def test_schema_matches_the_plugin_migrations(self):
        # an entry ends a line with `",` or is a named migration (`Name,`); a stale SCHEMA refuses every real database
        source = (Path(__file__).resolve().parents[2] / "plugin/common/player_store.cpp").read_text()
        block = source.split("constexpr const char* Migrations[] = {", 1)[1].split("\n};", 1)[0]
        lines = [line.strip() for line in block.splitlines()]
        self.assertEqual(identity.SCHEMA, sum(line.endswith('",') or re.fullmatch(r"\w+,", line) is not None for line in lines))

    def test_identity_tool_leaves_previous_and_future_profiles_untouched(self):
        path = self.root / "pd2r-player.sqlite3"
        for version in (9, 13, identity.SCHEMA + 1):
            with self.subTest(version=version):
                with closing(sqlite3.connect(path)) as db:
                    db.execute(f"PRAGMA user_version={version}")
                before = path.read_bytes()
                for read_only in (True, False):
                    with self.assertRaisesRegex(ValueError, "start core-rules"):
                        with identity.database(self.root, read_only=read_only):
                            self.fail("only the native store may migrate the profile")
                self.assertEqual(path.read_bytes(), before)
                self.assertEqual(identity.members(self.root, "First"), pair(1))

    def test_invader_choice_survives_enrollment_restore_and_reopen(self):
        with identity.database(self.root) as db:
            key = identity.file_key(self.root, "First")
            db.execute("INSERT INTO cosmetic_portal VALUES('local',?,4)", (key,))
            owner, original = identity.enroll(db, self.root, "First")
            revision = identity.character(db, original)["current_revision"]
            self.put("First", pair(2))
            identity.reconcile(db, self.root, original, revision)
            identity.manage(db, self.root, "restore", original, restore_revision=revision)
        with identity.database(self.root, read_only=True) as db:
            self.assertEqual(identity.members(self.root, "First"), pair(1))
            self.assertEqual(tuple(db.execute("SELECT * FROM cosmetic_portal").fetchone()), (owner, original, 4))

    def test_enrollment_moves_only_the_verified_save_history(self):
        key = identity.file_key(self.root, "First")
        with identity.database(self.root) as db:
            db.execute("INSERT INTO cosmetic_portal VALUES('local',?,2)", (key,))
            db.execute("INSERT INTO cosmetic_aura VALUES('local',?,6)", (key,))
            db.execute("INSERT INTO cosmetic_footsteps VALUES('local',?,2)", (key,))
            db.execute("INSERT INTO cosmetic_back VALUES('local',?,2)", (key,))
            db.execute("INSERT INTO character_time VALUES('local',?,123)", (key,))
            db.execute("INSERT INTO character_time VALUES('local','different-save',789)")
            db.execute("INSERT INTO lan_progress VALUES('local',?,zeroblob(16),100,12,NULL)", (key,))
            owner, character = identity.enroll(db, self.root, "First")
            self.assertEqual(db.execute("SELECT * FROM cosmetic_portal").fetchone()[:], (owner, character, 2))
            self.assertEqual(db.execute("SELECT * FROM cosmetic_aura").fetchone()[:], (owner, character, 6))
            self.assertEqual(db.execute("SELECT * FROM cosmetic_footsteps").fetchone()[:], (owner, character, 2))
            # the chosen Back moves with the save, never stranded on the local key (#3539)
            self.assertEqual([tuple(r) for r in db.execute("SELECT * FROM cosmetic_back")], [(owner, character, 2)])
            self.assertEqual(db.execute("SELECT created_unix_seconds FROM character_time "
                                        "WHERE account_id=? AND character_id=?", (owner, character)).fetchone()[0], 123)
            self.assertEqual(db.execute("SELECT amount FROM lan_progress WHERE profile_id=? AND character_id=?",
                                        (owner, character)).fetchone()[0], 12)
            self.assertIsNone(db.execute("SELECT 1 FROM character_time WHERE account_id='local' AND character_id=?",
                                         (key,)).fetchone())
            self.assertEqual(db.execute("SELECT created_unix_seconds FROM character_time WHERE account_id='local' "
                                        "AND character_id='different-save'").fetchone()[0], 789)

    def test_partial_save_holds_revision_and_restore_keeps_identity(self):
        with identity.database(self.root) as db:
            owner, original = identity.enroll(db, self.root, "First")
            first_revision = identity.character(db, original)["current_revision"]
            self.put("First", (pair(2)[0], pair(1)[1]))
            with self.assertRaises(ValueError):
                identity.reconcile(db, self.root, original, first_revision)
            self.assertEqual(identity.character(db, original)["current_revision"], first_revision)
            self.put("First", pair(2))
            advanced = identity.reconcile(db, self.root, original, first_revision)
            restored, restored_revision = identity.manage(db, self.root, "restore", original, restore_revision=first_revision)
            self.assertGreater(restored_revision, advanced)
            self.assertEqual(restored, original)
            self.assertEqual(identity.selected(db, self.root, original), (owner, original, identity.digest(pair(1)[0])))
            self.assertEqual(tuple(db.execute("SELECT d2s,d2rl FROM identity_displaced").fetchone()), pair(2))

    def test_replacing_the_native_file_does_not_reconcile_to_old_identity(self):
        with identity.database(self.root) as db:
            _, original = identity.enroll(db, self.root, "First")
            original_revision = identity.character(db, original)["current_revision"]
            os.replace(self.root / "First.d2s", self.root / "original.d2s")
            self.put("First", pair(1))
            with self.assertRaisesRegex(ValueError, "replaced"):
                identity.reconcile(db, self.root, original, original_revision)
            with self.assertRaisesRegex(ValueError, "replaced"):
                identity.selected(db, self.root, original)
            identity.manage(db, self.root, "restore", original)
            self.assertEqual(identity.selected(db, self.root, original)[1], original)

    def test_exact_existing_file_key_carries_legacy_home(self):
        with identity.database(self.root) as db:
            key = identity.file_key(self.root, "First")
            db.execute("INSERT INTO account VALUES('local')")
            db.execute("INSERT INTO character VALUES('local',?,4)", (key,))
            owner, original = identity.enroll(db, self.root, "First")
            self.assertEqual(db.execute(
                "SELECT home_act FROM character WHERE account_id=? AND id=?",
                (owner, original),
            ).fetchone()[0], 4)

    def test_rename_resumes_after_first_publication(self):
        original_publish = identity.publish_member
        with identity.database(self.root) as db:
            _, original = identity.enroll(db, self.root, "First")
            def interrupt(path, *args):
                if path.suffix == ".d2rl":
                    raise OSError("fixture interruption")
                original_publish(path, *args)
            with patch.object(identity, "publish_member", interrupt), self.assertRaises(OSError):
                identity.manage(db, self.root, "rename", original, "Changed")
            self.assertEqual(identity.members(self.root, "First"), pair(1))
            self.assertEqual(identity.members(self.root, "Changed"), (pair(1)[0], None))
            with self.assertRaises(ValueError):
                identity.selected(db, self.root, original)
        with identity.database(self.root) as db:
            identity.resume(db, self.root)
            identity.resume(db, self.root)
            self.assertEqual(identity.character(db, original)["locator"], "Changed")
            self.assertEqual(identity.members(self.root, "First"), (None, None))
            self.assertEqual(identity.members(self.root, "Changed"), pair(1))

    def test_interrupted_rename_preserves_a_byte_identical_replacement(self):
        with identity.database(self.root) as db:
            _, original = identity.enroll(db, self.root, "First")
            with patch.object(identity, "resume", side_effect=OSError("fixture interruption")), self.assertRaises(OSError):
                identity.manage(db, self.root, "rename", original, "Changed")
            os.replace(self.root / "First.d2s", self.root / "original.d2s")
            self.put("First", pair(1))
            with self.assertRaisesRegex(ValueError, "rename source was replaced"):
                identity.resume(db, self.root)
            self.assertEqual(identity.members(self.root, "First"), pair(1))
            self.assertEqual(identity.character(db, original)["locator"], "First")


if __name__ == "__main__":
    unittest.main()
