"""Build the approved Silver Smoke C effect from the installed Chronicle graph with AssetKit (#3529)."""

import hashlib
import re
import struct
from pathlib import Path

SOURCE = "data/hd/vfx/particles/character/common/FX_Chronicle_Footprint.particles"
TARGET = SOURCE.replace("Chronicle", "Genesis")


# Stock SHA-256 -> approved Silver Smoke C SHA-256. The PC scripts are reordered between builds,
# and non-PC compile caches differ. Keep each source paired with its own verified output.
OUTPUTS = {
    # 3.3.93847
    "efec50e226c2be7a56a7c8a01dee2713aef53fbbac1952f32639d1c7a737c800":
        "27d1c5bca9fb7854a9c47e741ade539f86cbab69d7c7a5942777f57cb11995df",
    # 3.4.95032
    "f05967dc76139c2f099c20acfea0f7105602b13f6d5c7cac48409fa33aa179e6":
        "c820ce123f8678d7e0941070652fb7c3172e83280f2b342cd1b7f5f4b35ac26c",
}


def generate(b: bytes) -> bytes:
    source = hashlib.sha256(b).hexdigest()
    if source not in OUTPUTS:
        raise ValueError(f"Unreviewed Chronicle graph {SOURCE} (SHA-256 {source})")
    sibling = _silver_smoke(b)
    if hashlib.sha256(sibling).hexdigest() != OUTPUTS[source]:
        raise ValueError(f"Unexpected Genesis particle output for Chronicle SHA-256 {source}")
    return sibling


def _silver_smoke(b: bytes) -> bytes:
    from assetkit.fx import graph, cbvm, lang
    from assetkit.formats.hd_particles import ParticleFile

    ops = [
        dict(op="prop", renderer="billboard", name="GradientRemap", value=False),
        dict(op="prop", renderer=[1, 4], name="Transparent.Type", value=2),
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
    ops.append(dict(op="prop", renderer=6, name="Transparent.Type", value=0))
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
                "Sparks": (1.9, 2.4, 3.2, 0.66),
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
            src = src.replace("self._9 * t0", "self._9 * t0 * 1.32").replace("t0 + 0.8", "t0 + 0.55")
        elif n in (235, 236):
            src = src.replace("0.15", "3.0").replace("self._7 * (", "self._7 * 1.35 * (")
        elif n in (462, 463, 580, 581):
            src = src.replace("* 0.1 * float3", "* 0.30 * float3")
            if n in (462, 463):
                src = src.replace(
                    "self._10 = xform_l2w_f_masked(t3, 17);",
                    "self._10 = xform_l2w_f_masked(t3 * float3(1.0 - self.lifeRatio * 0.42), 17);",
                ).replace("* self._A;", "* self._A * (1.0 - self.lifeRatio * self.lifeRatio);")
                src = (
                    src.replace("0.0375", "0.39")
                    .replace("0.075", "0.78")
                    .replace("scene.dt * 13.0", "scene.dt * 6.0")
                    .replace("scene.dt * 7.0", "scene.dt * 14.0")
                )
                src = src.replace(
                    "xform_l2w_f_masked(t3 *",
                    "xform_l2w_f_masked((t3 + float3((self._A - 0.75) * 2.6, 0.09, 0.0) * float3(sin(self.lifeRatio * 6.283185)) + float3(0.0, 0.18, 0.0)) *",
                )
            else:
                # Adjusted C keeps the trajectory and reduces the Sparks width curve to 75%.
                src = (
                    src.replace("scene.dt * 2.2", "scene.dt * 4.1")
                    .replace("* 0.32 *", "* 0.18 *")
                    .replace("* 0.30 *", "* 0.16 *")
                    .replace("0.0375", "0.105")
                    .replace("0.075", "0.21")
                )
        else:
            src = re.sub(r"(?m)^self\._18 = .*?;", "self._18 = float4(1.5, 1.4, 2.1, 0.9);", src)
            src = src.replace("self._F * t3", "self._F * t3 * 2.3")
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
