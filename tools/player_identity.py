"""Manage PD2R character UUIDs and verified Loader v6 save pairs."""

import argparse
import ctypes
from contextlib import contextmanager
import hashlib
import os
from pathlib import Path
import re
import sqlite3
import stat
import struct
import sys
from uuid import uuid4

APP_ID = 0x50443252
SCHEMA = 13  # plugin/common/player_store.cpp Migrations; test_player_identity checks they match
MAX_SAVE = 4 * 1024 * 1024
EXTENSIONS = (".d2s", ".d2rl")


def digest(data):
    return hashlib.sha256(data).digest()


def validate_pair(save, side):
    if save is None or side is None or not (21 <= len(save) <= MAX_SAVE and 92 <= len(side) <= MAX_SAVE):
        raise ValueError("a complete Loader v6 save pair is required")
    magic, version, size, checksum = struct.unpack_from("<4I", save)
    if (magic, version, size) != (0xAA55AA55, 0x44520006, len(save)):
        raise ValueError("unrecognized D2S header")
    actual = 0
    for byte in save[:12] + bytes(4) + save[16:]:
        actual = (((actual << 1) | (actual >> 31)) + byte) & 0xFFFFFFFF
    if actual != checksum:
        raise ValueError("D2S checksum mismatch")
    if (
        struct.unpack_from("<4sHHI", side) != (b"D2RL", 2, 44, len(side) - 44)
        or side[12:44] != digest(side[44:])
        or struct.unpack_from("<II", side, 52) != (checksum, len(save))
        or side[60:92] != digest(save)
    ):
        raise ValueError("D2RL integrity or pair link mismatch")


def save_mode(save):
    # Loader v6 uses the D2R status byte at 0x14, with hardcore in bit 2.
    return 2 if save[0x14] & 4 else 1


def record_mode(db, profile_id, character_id, mode):
    written = db.execute(
        "INSERT INTO progress_mode VALUES(?,?,?) ON CONFLICT(profile_id,character_id) "
        "DO UPDATE SET mode=excluded.mode WHERE progress_mode.mode=excluded.mode",
        (profile_id, character_id, mode),
    )
    if written.rowcount != 1:
        raise ValueError("hardcore mode changed for this progress identity")


def locator(name):
    if not re.fullmatch(r"[a-zA-Z_-]{2,15}", name) or name.lower() in {"con", "prn", "aux", "nul"}:
        raise ValueError("invalid native save basename")
    return name


def read_member(path):
    try:
        before = path.lstat()
    except FileNotFoundError:
        return None
    if not stat.S_ISREG(before.st_mode) or getattr(before, "st_file_attributes", 0) & 0x400:
        raise ValueError(f"save member is not a regular file: {path.name}")
    with path.open("rb") as stream:
        data = stream.read(MAX_SAVE + 1)
    after = path.stat()
    if len(data) > MAX_SAVE or (before.st_ino, before.st_mtime_ns, before.st_size) != (
        after.st_ino, after.st_mtime_ns, after.st_size
    ):
        raise ValueError(f"save member is oversized or changed while reading: {path.name}")
    return data


def members(root, name):
    paths = [root / (locator(name) + ext) for ext in EXTENSIONS]
    first = tuple(map(read_member, paths))
    if first != tuple(map(read_member, paths)):
        raise ValueError("save pair changed while reading")
    return first


def file_key(root, name):
    path = root / (locator(name) + ".d2s")
    before = path.lstat()
    if not stat.S_ISREG(before.st_mode) or getattr(before, "st_file_attributes", 0) & 0x400:
        raise ValueError("native save is not a regular file")
    if sys.platform != "win32":
        return f"{before.st_dev:x}:{before.st_ino:x}"
    import msvcrt
    with path.open("rb") as stream:
        handle = ctypes.c_void_p(msvcrt.get_osfhandle(stream.fileno()))
        get_info = ctypes.windll.kernel32.GetFileInformationByHandleEx
        identity = ctypes.create_string_buffer(24)
        basic = ctypes.create_string_buffer(40)
        if not get_info(handle, 18, identity, len(identity)) or not get_info(handle, 0, basic, len(basic)):
            raise OSError("could not read the Windows save file identity")
        serial, value = struct.unpack("<Q16s", identity.raw)
        created = struct.unpack_from("<q", basic.raw)[0]
        if created <= 0:
            raise ValueError("save creation time is unavailable")
        return f"{serial:016x}:{created:016x}:{value.hex()}"


def verified_members(root, name, expected_key=None):
    key = file_key(root, name)
    pair = members(root, name)
    if file_key(root, name) != key or (expected_key is not None and key != expected_key):
        raise ValueError("save file was replaced; restore its pair or retire and enroll the replacement")
    return pair, key


@contextmanager
def database(root, *, read_only=False):
    mode = "ro" if read_only else "rw"
    uri = (root.resolve() / "pd2r-player.sqlite3").as_uri() + f"?mode={mode}"
    db = sqlite3.connect(uri, uri=True, isolation_level=None, timeout=5)
    db.row_factory = sqlite3.Row
    try:
        stamp = tuple(db.execute(f"PRAGMA {field}").fetchone()[0] for field in ("application_id", "user_version"))
        if stamp != (APP_ID, SCHEMA):
            raise ValueError("start core-rules once to initialize or migrate the profile database")
        db.execute("PRAGMA foreign_keys=ON")
        db.execute("PRAGMA trusted_schema=OFF")
        db.execute("PRAGMA synchronous=FULL")
        yield db
    finally:
        db.close()


@contextmanager
def transaction(db):
    db.execute("BEGIN IMMEDIATE")
    try:
        yield
        db.commit()
    except BaseException:
        db.rollback()
        raise


def profile(db):
    db.execute("INSERT OR IGNORE INTO identity_profile(slot,id) VALUES(1,?)", (str(uuid4()),))
    return db.execute("SELECT id FROM identity_profile WHERE slot=1").fetchone()[0]


def character(db, identity):
    row = db.execute(
        "SELECT c.*, r.d2s, r.d2rl FROM identity_character c JOIN identity_revision r "
        "ON r.id=c.current_revision WHERE c.id=? AND c.locator IS NOT NULL", (identity,)
    ).fetchone()
    if row is None:
        raise ValueError("unknown active character UUID")
    return row


def revision(db, identity, pair):
    validate_pair(*pair)
    return db.execute(
        "INSERT INTO identity_revision(character_id,d2s_sha,d2rl_sha,d2s,d2rl) VALUES(?,?,?,?,?)",
        (identity, digest(pair[0]), digest(pair[1]), *pair),
    ).lastrowid


def enroll(db, root, name):
    name = locator(name)
    identity = str(uuid4())
    with transaction(db):
        require_settled(db)
        owner = profile(db)
        pair, key = verified_members(root, name)
        db.execute("INSERT INTO identity_character(id,profile_id,locator,file_key) VALUES(?,?,?,?)",
                   (identity, owner, name, key))
        db.execute("UPDATE identity_character SET current_revision=? WHERE id=?",
                   (revision(db, identity, pair), identity))
        for table, account, character_id in (("lan_progress", "profile_id", "character_id"),
                                              ("character_time", "account_id", "character_id"),
                                              ("cosmetic_aura", "account_id", "character_id"),
                                              ("cosmetic_portal", "account_id", "character_id"),
                                              ("cosmetic_footsteps", "account_id", "character_id"),
                                              ("cosmetic_back", "account_id", "character_id"),
                                              ("progress_mode", "profile_id", "character_id")):
            db.execute(f"UPDATE {table} SET {account}=?, {character_id}=? WHERE {account}='local' AND {character_id}=?",
                       (owner, identity, key))
        record_mode(db, owner, identity, save_mode(pair[0]))
        if sys.platform == "win32":
            created = max(0, (int(key.split(":")[1], 16) - 116444736000000000) // 10_000_000)
            db.execute("INSERT INTO character_time VALUES(?,?,?) ON CONFLICT DO NOTHING", (owner, identity, created))
        legacy = db.execute("SELECT home_act FROM character WHERE account_id='local' AND id=?", (key,)).fetchone()
        if legacy:
            db.execute("INSERT OR IGNORE INTO account VALUES(?)", (owner,))
            db.execute("INSERT INTO character VALUES(?,?,?)", (owner, identity, legacy["home_act"]))
    return owner, identity


def reconcile(db, root, identity, expected_revision):
    """Confirm an operator-selected native save after its writer has exited."""
    with transaction(db):
        require_settled(db)
        row = character(db, identity)
        if row["current_revision"] != expected_revision:
            raise ValueError("confirmed revision changed")
        pair, _ = verified_members(root, row["locator"], row["file_key"])
        if pair == (row["d2s"], row["d2rl"]):
            return expected_revision
        confirmed = revision(db, identity, pair)
        record_mode(db, row["profile_id"], identity, save_mode(pair[0]))
        db.execute("UPDATE identity_character SET current_revision=? WHERE id=?", (confirmed, identity))
        return confirmed


def require_settled(db):
    if db.execute("SELECT 1 FROM identity_publish").fetchone() is not None:
        raise ValueError("an interrupted operation is pending; run resume")


def publish_member(path, data, previous, operation):
    current = read_member(path)
    if current == data:
        return
    if current != previous:
        raise ValueError(f"unexpected save member; preserved {path.name}")
    staging = path.with_name(f".pd2r-{operation}-{path.name}.tmp")
    # A crash can leave this operation's staging file. The complete pair stays in SQLite.
    staging.unlink(missing_ok=True)
    with staging.open("xb") as stream:
        stream.write(data)
        stream.flush()
        os.fsync(stream.fileno())
    if previous is None:
        path.hardlink_to(staging)  # Create without replacing a path that appeared since the read.
        staging.unlink()
    else:
        staging.replace(path)


def resume(db, root):
    with transaction(db):
        op = db.execute(
            "SELECT p.*, r.d2s, r.d2rl, c.file_key FROM identity_publish p JOIN identity_revision r ON r.id=p.revision "
            "JOIN identity_character c ON c.id=p.character_id"
        ).fetchone()
        if op is None:
            return
        destination = op["destination"]
        pair = (op["d2s"], op["d2rl"])
        validate_pair(*pair)
        previous = (op["previous_d2s"], op["previous_d2rl"])
        observed = members(root, destination)
        if any(actual not in (old, new) for actual, old, new in zip(observed, previous, pair)):
            raise ValueError("unexpected destination member; preserved both paths")
        source = op["source"]
        if source and any(actual not in (None, expected) for actual, expected in zip(members(root, source), pair)):
            raise ValueError("unexpected source member; preserved both paths")
        for ext, data, old in zip(EXTENSIONS, pair, previous):
            publish_member(root / (locator(destination) + ext), data, old, op["revision"])
        verified, key = verified_members(root, destination)
        if verified != pair:
            raise ValueError("published save pair changed")
        if source:
            if read_member(root / (locator(source) + ".d2s")) is not None and file_key(root, source) != op["file_key"]:
                raise ValueError("rename source was replaced; preserved both paths")
            for ext in EXTENSIONS:
                (root / (locator(source) + ext)).unlink(missing_ok=True)
        db.execute("UPDATE identity_character SET locator=?,current_revision=?,file_key=? WHERE id=?",
                   (destination, op["revision"], key, op["character_id"]))
        db.execute("DELETE FROM identity_publish")


def manage(db, root, action, identity, destination=None, restore_revision=None):
    with transaction(db):
        require_settled(db)
        row = character(db, identity)
        source = row["locator"]
        pair = (row["d2s"], row["d2rl"])
        if action == "restore":
            destination = source
            old = db.execute(
                "SELECT d2s,d2rl FROM identity_revision WHERE character_id=? AND id=?",
                (identity, restore_revision or row["current_revision"]),
            ).fetchone()
            if old is None:
                raise ValueError("backup revision is not owned by this character")
            pair = tuple(old)
            previous = members(root, destination)
        else:
            destination = locator(destination)
            if destination.lower() == source.lower() or members(root, destination) != (None, None):
                raise ValueError("destination already exists")
            if db.execute("SELECT 1 FROM identity_character WHERE locator=?", (destination,)).fetchone():
                raise ValueError("destination belongs to an enrolled character")
            if pair != verified_members(root, source, row["file_key"])[0]:
                raise ValueError("source does not match its confirmed pair")
            previous = (None, None)
        if action == "copy":
            identity = str(uuid4())
            db.execute("INSERT INTO identity_character(id,profile_id) VALUES(?,?)", (identity, row["profile_id"]))
        new_revision = revision(db, identity, pair)
        record_mode(db, row["profile_id"], identity, save_mode(pair[0]))
        db.execute("INSERT INTO identity_publish VALUES(1,?,?,?,?,?,?)",
                   (identity, new_revision, source if action == "rename" else None, destination, *previous))
        if action == "restore" and previous != pair:
            db.execute("INSERT INTO identity_displaced VALUES(?,?,?)", (new_revision, *previous))
    resume(db, root)
    return identity, new_revision


def selected(db, root, identity):
    require_settled(db)
    row = character(db, identity)
    if verified_members(root, row["locator"], row["file_key"])[0] != (row["d2s"], row["d2rl"]):
        raise ValueError("selected save differs from the confirmed pair")
    return row["profile_id"], identity, digest(row["d2s"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("save_directory", type=Path)
    sub = parser.add_subparsers(dest="action", required=True)
    sub.add_parser("enroll").add_argument("name")
    for action in ("retire", "reconcile", "rename", "copy", "restore"):
        command = sub.add_parser(action)
        command.add_argument("character")
        if action in ("rename", "copy"):
            command.add_argument("destination")
        if action == "reconcile":
            command.add_argument("revision", type=int)
        if action == "restore":
            command.add_argument("revision", type=int, nargs="?")
    sub.add_parser("list")
    sub.add_parser("resume")
    opts = parser.parse_args()
    root = opts.save_directory.resolve()
    try:
        with database(root) as db:
            match opts.action:
                case "enroll":
                    print(*enroll(db, root, opts.name))
                case "list":
                    for row in db.execute("SELECT profile_id,id,locator,current_revision FROM identity_character"):
                        print(*row)
                case "retire":
                    with transaction(db):
                        require_settled(db)
                        character(db, opts.character)
                        db.execute("UPDATE identity_character SET locator=NULL WHERE id=?", (opts.character,))
                case "reconcile":
                    print(reconcile(db, root, opts.character, opts.revision))
                case "resume":
                    resume(db, root)
                case _:
                    print(*manage(db, root, opts.action, opts.character,
                                  getattr(opts, "destination", None), getattr(opts, "revision", None)))
    except (OSError, ValueError, sqlite3.Error) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
