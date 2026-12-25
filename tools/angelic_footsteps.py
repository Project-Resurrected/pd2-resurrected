"""Build the white-gold Angelic Footprints effect from the installed Chronicle graph with AssetKit (#3538)."""

import hashlib
import re
import struct
from pathlib import Path

from genesis_footsteps import SOURCE

TARGET = SOURCE.replace("Chronicle", "Angelic")

# Stock SHA-256 -> reviewed Angelic SHA-256, per D2R build (as genesis_footsteps.OUTPUTS).
OUTPUTS = {
    # 3.3.93847
    "efec50e226c2be7a56a7c8a01dee2713aef53fbbac1952f32639d1c7a737c800":
        "75942a8473c351ec98089a188a0ab71e74aeec5016582dfc9a575324a8074811",
    # 3.4.95032
    "f05967dc76139c2f099c20acfea0f7105602b13f6d5c7cac48409fa33aa179e6":
        "8ca21ec7068fb94a26abf53bf915d569e1c5ae77a2deecfbd45ca6d650d66fab",
}


def generate(b: bytes) -> bytes:
    source = hashlib.sha256(b).hexdigest()
    if source not in OUTPUTS:
        raise ValueError(f"Unreviewed Chronicle graph {SOURCE} (SHA-256 {source})")
    sibling = _white_gold(b)
    if hashlib.sha256(sibling).hexdigest() != OUTPUTS[source]:
        raise ValueError(f"Unexpected Angelic particle output for Chronicle SHA-256 {source}")
    return sibling


def _white_gold(b: bytes) -> bytes:
    """A white core in a gold halo: the Chronicle print's rays and sparks turn white-gold and the sparks rise as they fade."""
    from assetkit.fx import graph, cbvm, lang
    from assetkit.formats.hd_particles import ParticleFile

    # The stock fire-aura gradient tints every billboard gold. Without it the colours below decide the tone.
    pf = graph.PFile.read(graph.apply_edits(b, [dict(op="prop", renderer="billboard", name="GradientRemap", value=False)]))
    for layer in graph.load(pf.data()).layers:
        for field in layer.fields:
            if not any(i.endswith(":Color.Color") for i in field.inputs):
                continue
            f = pf.obj(field.obj)
            if not f.u32(3, 0) & 4:
                continue
            lo = pf.obj(layer.obj)
            tab = lo.get(0)
            rgba = {
                "Glow": (2.6, 1.8, 0.6, 1.0),  # gold halo
                "Burst Spark": (2.6, 2.45, 2.1, 1.0),  # white core
                "Sparks": (2.6, 2.3, 1.6, 0.85),
            }[layer.name]
            f.set(4, struct.pack("<I", len(tab) // 32))
            lo.set(0, tab + struct.pack("<4f", *rgba) + bytes(16), 16)
    file = ParticleFile(pf.data())
    updates = []
    for sc in cbvm.scripts(file):
        n = sc.obj + 1
        if n not in (141, 142, 462, 463, 580, 581, 730, 731):
            continue
        src = lang.decompile(sc)
        if n in (141, 142):  # burst rays: warm white
            src = re.sub(r"(?m)^self\._13 = .*?;", "self._13 = float4(2.4, 2.3, 2.0, 1.0);", src)
        elif n in (462, 463, 580, 581):  # sparks rise as they fade
            for old in ("self._10 = xform_l2w_f_masked(t3, 17);", "self._D = xform_l2w_f_masked(t1, 17);"):
                src = src.replace(old, old.replace(", 17)", " + float3(0.0, self.lifeRatio * 1.2, 0.0), 17)"))
        else:  # floor rays: pale gold
            src = re.sub(r"(?m)^self\._18 = .*?;", "self._18 = float4(2.0, 1.7, 1.0, 0.9);", src)
        result = lang.compile(src, base=sc)
        result.obj = sc.obj
        updates.append(result)
    if len(updates) != 8:
        raise ValueError("Unexpected Chronicle script count")
    return cbvm.write_scripts(file, updates)


def build(storage, data: Path) -> None:
    sibling = generate(storage.read("data:" + SOURCE))
    target = data / TARGET.removeprefix("data/")
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(sibling)
    if target.read_bytes() != sibling:
        raise OSError("Could not verify Angelic particle output")
