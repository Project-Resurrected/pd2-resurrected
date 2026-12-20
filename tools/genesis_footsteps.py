"""Build the approved low smoke effect from the installed Chronicle graph with AssetKit (#3529)."""

import hashlib
import re
import struct
from pathlib import Path

SOURCE = "data/hd/vfx/particles/character/common/FX_Chronicle_Footprint.particles"
TARGET = SOURCE.replace("Chronicle", "Genesis")


# Stock SHA-256 -> approved low smoke SHA-256. The PC scripts are reordered between builds,
# and non-PC compile caches differ. Keep each source paired with its own verified output.
OUTPUTS = {
    # 3.3.93847
    "efec50e226c2be7a56a7c8a01dee2713aef53fbbac1952f32639d1c7a737c800":
        "65a6b74b2c773d0e474fb42d65dc7a62e09d6925d64e44b4cad87a07fcfe20d5",
    # 3.4.95032
    "f05967dc76139c2f099c20acfea0f7105602b13f6d5c7cac48409fa33aa179e6":
        "ac35a1cc170cb38a566a69178ab71f9c8c81b96d42a0db9063b46d50ded6fb17",
}


def generate(b: bytes) -> bytes:
    source = hashlib.sha256(b).hexdigest()
    if source not in OUTPUTS:
        raise ValueError(f"Unreviewed Chronicle graph {SOURCE} (SHA-256 {source})")
    sibling = _low_smoke(b)
    if hashlib.sha256(sibling).hexdigest() != OUTPUTS[source]:
        raise ValueError(f"Unexpected Genesis particle output for Chronicle SHA-256 {source}")
    return sibling


def _low_smoke(b: bytes) -> bytes:
    from assetkit.fx import graph, cbvm, lang
    from assetkit.formats.hd_particles import ParticleFile

    ops = [
        dict(op="prop", renderer="billboard", name="GradientRemap", value=False),
        dict(op="prop", renderer=[1, 4, 5], name="Transparent.Type", value=2),
        dict(op="enable", renderer=[2, 3], on=False),
    ]
    tex = "data/hd/vfx/textures/"
    for index, path in [
        (1, "mask/t_fx_generic_smoke_mask_01"),
        (4, "mask/vfx_thin_smoke_mask_01"),
        (5, "mask/vfx_thin_smoke_mask_01"),
    ]:
        ops.append(dict(op="texture", renderer=index, name="Blend.TextureBase", path=tex + path + ".texture"))
    ops.append(
        dict(op="texture", renderer=1, name="Blend.TextureBlend", path=tex + "noise/t_fx_wispythready_noise.texture")
    )
    pf = graph.PFile.read(graph.apply_edits(b, ops))
    for layer in graph.load(pf.data()).layers:
        for field in layer.fields:
            if not any(i.endswith(":Color.Color") for i in field.inputs):
                continue
            f = pf.obj(field.obj)
            if not f.u32(3, 0) & 4:
                continue
            lo = pf.obj(layer.obj)
            tab = lo.get(0)
            # Give the colour its own default. Other streams may share white.
            rgba = {
                "Glow": (0.001, 0.001, 0.002, 1.0),
                "Burst Spark": (0.002, 0.001, 0.003, 1.0),
                "Sparks": (0.53, 0.52, 0.62, 0.60),
            }[layer.name]
            f.set(4, struct.pack("<I", len(tab) // 32))
            lo.set(0, tab + struct.pack("<4f", *rgba) + bytes(16), 16)
    file = ParticleFile(pf.data())
    updates = []
    for sc in cbvm.scripts(file):
        n = sc.obj + 1
        if n not in (141, 142, 235, 236, 462, 463, 580, 581, 730, 731):
            continue
        src = lang.decompile(sc)
        if n in (141, 142):
            src = re.sub(r"(?m)^self\._13 = .*?;", "self._13 = float4(0.001, 0.001, 0.002, 1.0);", src)
            src = src.replace("self._9 * t0", "self._9 * t0 * " + "0.88").replace("t0 + 0.8", "t0 + " + "0.85")
        elif n in (235, 236):
            src = src.replace("0.15", "3.0").replace("self._7 * (", "self._7 * " + "0.98" + " * (")
        elif n in (462, 463, 580, 581):
            src = src.replace("* 0.1 * float3", "* " + "0.39" + " * float3")
            if n in (462, 463):
                src = src.replace(
                    "self._10 = xform_l2w_f_masked(t3, 17);",
                    "self._10 = xform_l2w_f_masked(t3 * float3(1.0 - self.lifeRatio * 0.42), 17);",
                ).replace("* self._A;", "* self._A * (1.0 - self.lifeRatio * self.lifeRatio);")
                src = (
                    src.replace("0.0375", "0.185")
                    .replace("0.075", "0.37")
                    .replace("scene.dt * 13.0", "scene.dt * " + "10.4")
                    .replace("scene.dt * 7.0", "scene.dt * " + "4.0")
                )
                src = src.replace(
                    "xform_l2w_f_masked(t3 *",
                    "xform_l2w_f_masked((t3 + float3((self._A - 0.75) * 1.3, 0.09, 0.0) * float3(sin(self.lifeRatio * 6.283185)) + float3(0.0, 0.18, 0.0)) *",
                )
            else:
                src = src.replace("0.0375", "0.054").replace("0.075", "0.108")
        else:
            src = re.sub(r"(?m)^self\._18 = .*?;", "self._18 = float4(0.47, 0.47, 0.55, 0.78);", src)
            src = src.replace("self._F * t3", "self._F * t3 * " + "0.98")
        result = lang.compile(src, base=sc)
        result.obj = sc.obj
        updates.append(result)
    if len(updates) != 10:
        raise ValueError("Unexpected Chronicle script count")
    return cbvm.write_scripts(file, updates)


def build(storage, data: Path) -> None:
    sibling = generate(storage.read("data:" + SOURCE))
    target = data / TARGET.removeprefix("data/")
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(sibling)
    if target.read_bytes() != sibling:
        raise OSError("Could not verify Genesis particle output")
