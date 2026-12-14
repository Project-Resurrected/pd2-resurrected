"""Skill icon sheets. A glyph line overrides both frames of a PD2R pair in every resolution using the
original transparent artwork on the shared sheet's two stock blanks. Other frames follow the import below.
skilldesc IconCel picks a frame of the skill's sheet, and PD2 points its new
skills past D2R's HD strips (blank icons in the skill tree).

merge/skill-icons.txt lists the classes (charclass codes) whose sheet PD2 ships in pd2assets.mpq (pd2_extract pulls
data/global/ui/spells/<xx>skillicon.dc6); the shared sheet of class-less skills, item charges and oskills
(skillicon.dc6, HD strip spells/submenu/skillicon) is rebuilt whenever PD2 ships it. For each, the classic DC6 is PD2's
file as it is, and the HD strip (with its .lowend twin) has a frame per DC6 frame: D2R's own HD frame where PD2's
classic frame is D2R's or PD2 has none, else PD2's frame upscaled and redrawn in D2R's style (pd2_art.icon_style;
normal and pressed frames alike, PD2's DC6 holds both) at the HD strip's size per classic pixel; the .lowend twin
likewise from D2R's .lowend frames, at its own stride (frame + 2, not half the HD's). Trailing vanilla frames past
D2R's strip are left off (the barbarian's DC6 has 156, D2R's strip 60). A listed class with no PD2 sheet, or an
extracted sheet whose class is not listed, fails the merge.

A line `hireable <class> <IconCel>` appends that frame of the class's sheet (as this rule built it, else D2R's) to D2R's
merc skill sheet (spells/hireables/hrskillicon, skilldesc HireableIconCel), in line order after D2R's frames: PD2's
Ascendant casts class skills that sheet has no frame for (#271). merge/tables.json points their HireableIconCel there.

A line `pressed <IconCel>` appends that frame of the shared sheet to it twice more, as a normal and a darker pressed
frame (PD2's shared sheet pairs none past cel 24, so D2R drew the next skill's icon on a pressed button, #689);
merge/tables.json points the skill's IconCel at the first (Force Move, "Move Only"), and the rule checks it.
"""
from __future__ import annotations

import json
from pathlib import Path

import pd2_art
from pd2_art import modkit


class SkillIconError(ValueError):
    pass


def read_lines(path: Path) -> list[str]:
    return [line.strip() for line in path.read_text("utf-8").splitlines() if line.strip() and not line.startswith("#")]


def composite(images, plate, glyph, pressed):
    """Blend only the ink. The stock depressed button moves the symbol down one pixel."""
    w, h, base = plate
    ink = images.scale(glyph, w, h)[2]
    out = bytearray(base)
    for i in range(0, len(ink) - pressed * w * 4, 4):
        alpha = ink[i + 3]
        if alpha:
            j = i + pressed * w * 4
            for channel in range(3):
                out[j + channel] = (ink[i + channel] * alpha + base[j + channel] * (255 - alpha) + 127) // 255
    return w, h, bytes(out)


def apply(rule: Path, pd2_data: Path, d2r_data: Path, out_data: Path) -> None:
    """pd2_merge rule kind for merge/skill-icons.txt."""
    dc6, hd, images = modkit()
    art_dir = rule.parent / "art"
    lines = read_lines(rule)
    hireable = [line.split() for line in lines if line.startswith("hireable ")]
    pressed_lines = [line.split() for line in lines if line.startswith("pressed ")]
    bad_pressed = [" ".join(p) for p in pressed_lines if len(p) != 2 or not p[1].isdigit()]
    if bad_pressed:
        raise SkillIconError(f"not `pressed <IconCel>`: {'; '.join(bad_pressed)}")
    pressed = [int(p[1]) for p in pressed_lines]
    glyphs = {}
    for line in lines:
        if line.startswith("glyph "):
            _, owner, number, name = line.split()
            cel = int(number)
            group = glyphs.setdefault(owner, {})
            if owner not in (*hd.CLASSES, "shared") or cel < 0 or cel % 2 or cel in group:
                raise SkillIconError(f"invalid or duplicate glyph pair: {line}")
            group[cel] = images.read_png(art_dir / "skill-glyphs" / (name + ".png"))
    classes = [line for line in lines if not line.startswith(("hireable ", "pressed ", "glyph "))]
    bad = [" ".join(h) for h in hireable if len(h) != 3 or h[1] not in hd.CLASSES or not h[2].isdigit()]
    if bad:
        raise SkillIconError(f"not `hireable <class> <IconCel>`: {'; '.join(bad)}")
    unknown = [c for c in classes if c not in hd.CLASSES]
    if unknown:
        raise SkillIconError(f"not a class: {', '.join(unknown)}")
    paths = {c: [Path(p).relative_to("data") for p in hd.icon_paths(c)] for c in classes}
    listed = {classic.name for _, classic in paths.values()}
    extra = sorted(p.name for p in (pd2_data / "global" / "ui" / "spells").glob("??skillicon.dc6") if p.name not in listed)
    if extra:
        raise SkillIconError(f"PD2 sheets not listed: {', '.join(extra)}")
    palette = dc6.palette((d2r_data / "global" / "palette" / "units" / "pal.dat").read_bytes())
    sheets = [(c, *paths[c]) for c in classes]
    # A glyph-only class (Amazon) has no PD2 sheet. Preserve every other native pair.
    sheets.extend((c, *(Path(p).relative_to("data") for p in hd.icon_paths(c)))
                  for c in glyphs if c != "shared" and c not in classes)
    shared = Path("hd") / "global" / "ui" / "spells" / "submenu" / "skillicon.sprite"
    generic = Path("global") / "ui" / "spells" / "skillicon.dc6"
    if (pd2_data / generic).is_file():
        sheets.append(("shared", shared, generic))
    every = [Path(hd.icon_paths(c)[0]).relative_to("data") for c in hd.CLASSES]  # "": the shared sheet
    plates = {}

    def hd_frames(sprite: Path, kind: int) -> list:
        """A D2R strip's normal (kind 0) or pressed (kind 1) frames."""
        strip, fw, n_hd = images.read_sprite(d2r_data / sprite)
        return [images.crop(strip, j * (strip[0] // n_hd), 0, fw, strip[1]) for j in range(kind, n_hd, 2)]
    for c, sprite, classic in sheets:
        source = pd2_data if c == "shared" or c in classes else d2r_data
        if not (source / classic).is_file():
            raise SkillIconError(f"{c}: no {classic.as_posix()} in pd2-data: run tools/pd2_extract.py")
        pd2, d2r = dc6.read(source / classic), dc6.read(d2r_data / classic)
        n_hd = images.read_sprite(d2r_data / sprite)[2]
        n = len(pd2)
        while n > n_hd and n <= len(d2r) and pd2[n - 1] == d2r[n - 1]:
            n -= 1
        n = max(n, n_hd)  # D2R's HD frames past PD2's sheet stay
        extra = pressed if c == "shared" else []
        if extra:  # each pressed pair must sit on this sheet, and merge/tables.json must point Force Move at it
            bad = [k for k in extra if k >= min(n, len(pd2))]
            if bad:
                raise SkillIconError(f"pressed {bad[0]}: the shared sheet has {min(n, len(pd2))} frames")
            tables = rule.parent / "tables.json"  # absent in the synthetic tests
            if tables.is_file():
                cells = json.loads(tables.read_text("utf-8")).get("skilldesc", {}).get("cells", {})
                icons = {str(v.get("IconCel")) for v in cells.values()}
                for i, k in enumerate(extra):
                    if str(n + 2 * i) not in icons:
                        raise SkillIconError(f"pressed {k}: its frames are cels {n + 2 * i} and {n + 2 * i + 1}; "
                                             f"point the skill's IconCel in merge/tables.json at {n + 2 * i}")
        keep = [k >= len(pd2) or k < n_hd and k < len(d2r) and pd2[k] == d2r[k] for k in range(n)]
        custom = glyphs.pop(c, {})
        if any(k + 1 >= n + 2 * len(extra) for k in custom):
            raise SkillIconError(f"{c}: glyph pair outside sheet")
        styles = {}

        def finish(name, frame, up):
            k = int(name.rsplit("/", 1)[1])  # PD2's shared sheet stops pairing normal and pressed frames at 24
            kind = int(k % 2 == 1 and pd2_art.darker_copy(frame, dc6.decode(pd2[k - 1], palette)))
            if kind not in styles:
                if kind not in plates:  # every D2R sheet's: one sheet's icons share motifs (pd2_art.icon_style)
                    plates[kind] = [f for s in every if (d2r_data / s).is_file() for f in hd_frames(s, kind)]
                styles[kind] = pd2_art.icon_style(
                    hd_frames(sprite, kind), [dc6.decode(d2r[j], palette) for j in range(kind, min(len(d2r), n_hd), 2)],
                    plates[kind])
            return styles[kind](frame, up)
        art = pd2_art.upscale(art_dir, {f"spells/{classic.stem}/{k}": dc6.decode(pd2[k], palette)
                                        for k in range(n) if not keep[k] and k - k % 2 not in custom}, finish)
        for sheet in (sprite, sprite.with_name(sprite.name.replace(".sprite", ".lowend.sprite"))):
            strip, fw, _ = images.read_sprite(d2r_data / sheet)
            stride, per_px = strip[0] // n_hd, fw / d2r[0][0]  # HD pixels per classic pixel
            if n * stride > hd.MAX_STRIP:
                raise SkillIconError(f"{c}: {n} frames is past D2R's {hd.MAX_STRIP} px strip")
            frames = [None if k - k % 2 in custom else
                      images.crop(strip, k * stride, 0, stride, strip[1]) if keep[k] else
                      images.scale(art[f"spells/{classic.stem}/{k}"], round(pd2[k][0] * per_px),
                                   round(pd2[k][1] * per_px)) for k in range(n)]
            for k in extra:  # a normal frame and a darker pressed one, at n + 2i and n + 2i + 1
                w, h, px = frames[k]
                frames += [frames[k], (w, h, bytes(v if i % 4 == 3 else v * 3 // 4 for i, v in enumerate(px)))]
            if custom:
                blank = shared.with_name(sheet.name.replace(sprite.stem, shared.stem))
                base, width, count = images.read_sprite(d2r_data / blank)
                for kind in (0, 1):
                    plate = images.crop(base, kind * (base[0] // count), 0, width, base[1])
                    for cel, glyph in custom.items():
                        frames[cel + kind] = composite(images, plate, glyph, kind)
            if (n + len(extra) * 2) * stride > hd.MAX_STRIP:
                raise SkillIconError(f"{c}: {n + len(extra) * 2} frames is past D2R's {hd.MAX_STRIP} px strip")
            images.write_sprite(out_data / sheet, images.hstack(frames, stride, strip[1]), fw, len(frames), lowend=False)
        (out_data / classic).parent.mkdir(parents=True, exist_ok=True)
        if extra or custom:
            legacy = pd2
            if extra:
                legacy = (pd2 + [pd2[extra[0]]] * n)[:n] + [f for k in extra for f in (pd2[k], pd2[k])]
            if custom:
                for kind, frame in enumerate(dc6.read(d2r_data / generic)[:2]):
                    plate = dc6.decode(frame, palette)
                    for cel, glyph in custom.items():
                        legacy[cel + kind] = dc6.encode(composite(images, plate, glyph, kind), palette)
            dc6.write(out_data / classic, legacy)
        else:
            (out_data / classic).write_bytes((pd2_data / classic).read_bytes())
        print(f"  skill-icons: {c} {n} HD frames ({keep.count(False)} from PD2)")
    if glyphs:
        raise SkillIconError(f"glyphs without sheets: {sorted(glyphs)}")
    if hireable:
        hire = Path("hd") / "global" / "ui" / "spells" / "hireables" / "hrskillicon.sprite"
        for sheet in (hire, hire.with_name("hrskillicon.lowend.sprite")):
            strip, fw, n_hd = images.read_sprite(d2r_data / sheet)
            stride = strip[0] // n_hd
            frames = [images.crop(strip, k * stride, 0, stride, strip[1]) for k in range(n_hd)]
            for _, c, cel in hireable:
                src = Path(hd.icon_paths(c)[0]).relative_to("data")
                if sheet.name.endswith(".lowend.sprite"):
                    src = src.with_name(src.name.replace(".sprite", ".lowend.sprite"))
                built = out_data / src  # this rule's class sheet, else D2R's
                src_strip, _, src_n = images.read_sprite(built if built.is_file() else d2r_data / src)
                if int(cel) >= src_n or src_strip[0] // src_n != stride or src_strip[1] != strip[1]:
                    raise SkillIconError(f"hireable {c} {cel}: no frame of {stride} x {strip[1]} px in {src.name}")
                frames.append(images.crop(src_strip, int(cel) * stride, 0, stride, strip[1]))
            # lowend=False on the .lowend twin too: it is written as it is, not halved from the HD sheet
            images.write_sprite(out_data / sheet, images.hstack(frames, stride, strip[1]), fw, len(frames),
                                lowend=False)
        print(f"  skill-icons: hireables {len(hireable)} frames from cel {n_hd}")
