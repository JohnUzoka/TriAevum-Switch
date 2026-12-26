"""Build the MM3D deko3d pack on Linux. Pass additional deko3d_shaders directories as arguments."""

import argparse
from collections import defaultdict
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def fragment_parts(source):
    # The PC and Switch generators share the six TEV stages but emit different
    # lighting code and two different depth paths. Ignore fallback shaders.
    marker = b"    // OOT3D_PICA_LIGHTING_EXTENSION_POINT\n"
    before, split, body = source.partition(marker)
    combiner, depth, after = body.partition(b"    float pica_z_over_w")
    if split and depth and b"precise vec3 color_output_0" in combiner:
        return before + split, combiner, depth + after


def switch_variants(inventory, captures):
    """Predict additional texts. Only an exact full shader key can select one."""
    by_combiner = defaultdict(set)
    by_lighting = defaultdict(set)
    for path in inventory.glob("frag_*.glsl"):
        parts = fragment_parts(path.read_bytes())
        if parts:
            lighting, combiner, depth = parts
            by_combiner[combiner].add(lighting)
            by_lighting[lighting].add((combiner, depth))

    # A single material may occur under several lighting setups. Only expand
    # families where the observed combiners together identify one PC prefix.
    families = {}
    raster = {}
    for directory in captures:
        for path in directory.glob("frag_*.glsl"):
            parts = fragment_parts(path.read_bytes())
            if not parts:
                continue
            lighting, combiner, depth = parts
            if combiner in by_combiner:
                matches = by_combiner[combiner]
                families.setdefault(lighting, matches.copy()).intersection_update(matches)
            if b"float pica_depth = gl_FragCoord.z;" in depth:
                raster[b"float fog_index" in depth] = depth

    for lighting, matches in families.items():
        if len(matches) != 1:
            continue
        for combiner, depth in by_lighting[next(iter(matches))]:
            yield lighting + combiner + depth
            fixed = raster.get(b"float fog_index" in depth)
            if fixed:
                yield lighting + combiner + fixed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("captures", type=Path, nargs="*")
    args = parser.parse_args()

    root = Path(__file__).resolve().parents[2]
    build = Path(os.getenv("MM3D_SWITCH_BUILD_DIR", root / "build-switch")).resolve()
    work = Path(os.getenv("MM3D_WORK_DIR", Path.home() / "Downloads/MM3D-PC-Linux/work"))
    inventory = Path(os.getenv("MM3D_SHADER_INVENTORY", work.parent / "data/shader_corpus/all_shaders.json"))
    json_dir = Path(os.getenv("MM3D_NLOHMANN_JSON_DIR", Path.home() / "mm3d-switch/njson/share/cmake/nlohmann_json"))
    include = json_dir.resolve().parents[2] / "include"
    uam = Path(os.getenv("DEVKITPRO", "/opt/devkitpro")) / "tools/bin/uam"
    for path in (inventory, include / "nlohmann/json.hpp", uam):
        if not path.is_file():
            parser.error(f"missing shader build input: {path}")
    for directory in args.captures:
        if not directory.is_dir():
            parser.error(f"missing shader capture directory: {directory}")

    output = build / "shadercache/deko3d.pack"
    output.parent.mkdir(parents=True, exist_ok=True)
    pica = root / "tools/oot3d/native_pica_frontend"
    runtime = root / "runtime/three_ds_recomp"
    tools = root / "tools/oot3d"
    with tempfile.TemporaryDirectory(dir=build, prefix="mm3d-shaders-") as temp:
        dump = Path(temp) / "dump"
        sources = Path(temp) / "sources"
        pack = Path(temp) / "deko3d.pack"
        # This executable runs on Linux, independently of the Switch toolchain.
        subprocess.run([
            os.getenv("HOST_CXX", "g++"), "-std=c++20", "-ffunction-sections",
            "-fdata-sections", "-Wl,--gc-sections", f"-I{include}", f"-I{pica}",
            f"-I{tools}/third_party/azahar_pica", f"-I{runtime}/include",
            tools / "deko3d_parametric_glsl_dump.cpp",
            runtime / "src/fast/renderer3ds/pica_gl_shader_dialect.cpp",
            runtime / "src/fast/renderer3ds/pica_tev_program.cpp",
            runtime / "src/fast/oot3d/pica_fragment_lighting.cpp",
            pica / "oot3d_native_pica_fragment_shader_gen.cpp",
            pica / "oot3d_native_pica_fragment_lighting_gen.cpp",
            pica / "oot3d_native_pica_proctex.cpp", "-o", dump,
        ], check=True)
        subprocess.run([dump, sources, inventory], check=True)
        if args.captures:
            sys.path.insert(0, str(tools))
            from deko3d_shader_pack import FRAGMENT, shader_text_key
            variants = set(switch_variants(sources, args.captures))
            for source in variants:
                key = shader_text_key(FRAGMENT, source)
                path = sources / f"frag_{key:016x}.glsl"
                if not path.exists():
                    path.write_bytes(source)
            print(f"Prepared {len(variants)} Switch fragment variants", flush=True)
        command = [sys.executable, tools / "deko3d_shader_pack.py", "--uam", uam, "-j", "12", "-o", pack]
        # Retain additional stages captured in earlier hardware runs.
        if output.is_file():
            command.extend(["--pack", output])
        for directory in [sources, *args.captures]:
            command.extend(["--glsl", directory])
        subprocess.run(command, check=True)
        subprocess.run([dump, "--verify", pack, sources, *args.captures], check=True)
        pack.replace(output)
    print(f"Copy {output} to sdmc:/switch/mm3d/shadercache/deko3d.pack")


if __name__ == "__main__":
    main()
