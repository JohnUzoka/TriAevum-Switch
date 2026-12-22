#!/usr/bin/env python3
"""Host checks of the config/grass_lod shaders (SWITCH_PORT.md "Grass on deko3d: cost per tuft").

grass_lod_common.glsl runs on the CPU (glsl_eval.py, binary32) and these tests check:
  - no pop where a tuft changes draw: the 5-blade layout at morph 1 is the 3-blade one at
    morph 0, and the 3-blade one at morph 1 the 1-blade one; the blades that go away have no
    width left; the blades' summed width (the covered area) is the same at every morph;
  - the 5-blade layout at morph 0 is test.9's tuft (grass_vsh.glsl's formulas);
  - the level coordinate equals the C++ one the cull worker uses (GrassLodCoordinate, the
    same sample values as oot3d_grass_switch_tests) and is 0 near the camera;
  - the integer hash is lowbias32 (as MixGrassBits), the blade randoms are in [0, 1);
  - grass_lod_vsh.glsl's float division finds tuft and corner of every vertex of every
    draw (exhaustive: 65536 tufts of 5, 3 and 1 blades);
  - the tuft pass's lit root and tip colours, interpolated by the height, give
    grass_vsh.glsl's per-vertex colour (its lines run as they are in the file).

  - the Fine grass style (config/grass_style = fine): its blades the PC's curve and wind;
    collisions preserve that curve's height, including every near and far mesh row.

    python3 tests/switch/test_grass_lod.py
"""
import array
import hashlib
import math
import random
import re
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from glsl_eval import Program, Vec, f32  # noqa: E402

REPO = HERE.parent.parent
GRASS = REPO / "tools/oot3d/deko3d_grass"
PIXELS = (2.4, 1.8, 1.2, 0.9)  # kGrassLodPixels


# grass_lod_blade's out parameters as one vector (glsl_eval returns no out parameters).
LAYOUT = """
vec3 test_lod_blade(float blade, float from, float target, float to, float morph, vec3 random) {
    float centre;
    float halfBase;
    float tip;
    grass_lod_blade(blade, from, target, to, morph, random, centre, halfBase, tip);
    return vec3(centre, halfBase, tip);
}
"""


def common():
    # glsl_eval has no matrices; the tests call no function that reads this one.
    text = (GRASS / "grass_lod_common.glsl").read_text().replace("mat4 grass_position_to_clip;",
                                                                   "vec4 grass_position_to_clip[4];")
    return Program(text + LAYOUT)


def lowbias32(value):
    value &= 0xFFFFFFFF
    value ^= value >> 16
    value = (value * 0x7FEB352D) & 0xFFFFFFFF
    value ^= value >> 15
    value = (value * 0x846CA68B) & 0xFFFFFFFF
    value ^= value >> 16
    return value


def cpp_coordinate(focal, minimum, distance, half_width):
    """GrassLodCoordinate (grass_instance_stream.cpp) in binary32."""
    slot = f32(f32(f32(2.0 * half_width) * focal) / max(distance, 1.0))
    to_three = min(max(f32(f32(PIXELS[0] - slot) / f32(PIXELS[0] - PIXELS[1])), 0.0), 1.0)
    to_one = min(max(f32(f32(PIXELS[2] - slot) / f32(PIXELS[2] - PIXELS[3])), 0.0), 1.0)
    ramp = f32(2.0 / minimum)
    limit = f32(2.0 * min(max(f32(f32(distance - minimum) * ramp), 0.0), 1.0))
    return min(f32(to_three + to_one), limit)


class GrassLodLayout(unittest.TestCase):
    """grass_lod_blade: the levels' layouts and the morphs between them."""

    @classmethod
    def setUpClass(cls):
        cls.program = common()
        cls.randoms = [Vec([f32(random.Random(seed).random()) for _ in range(3)]) for seed in range(40)]

    def layout(self, b, blades, target, morph, rnd):
        return tuple(self.program.call("test_lod_blade", f32(b), f32(1.0 / blades), f32(target),
                                       f32(1.0 / target), f32(morph), rnd).c)

    def test_a_level_change_shows_the_same_blades(self):
        for rnd in self.randoms:
            for blades, target in ((5, 3), (3, 1)):
                for b in range(blades):
                    end = self.layout(b, blades, target, 1.0, rnd)
                    if b < target:
                        start = self.layout(b, target, 1, 0.0, rnd)
                        for got, want in zip(end, start):
                            self.assertAlmostEqual(got, want, delta=1.0e-6, msg=(blades, target, b))
                    else:
                        centre, half_base, tip = end
                        self.assertEqual(half_base, 0.0)  # no width: no pixel
                        self.assertEqual(tip, centre)

    def test_the_covered_width_stays_the_same_through_a_morph(self):
        for rnd in self.randoms[:10]:
            for blades, target in ((5, 3), (3, 1)):
                for step in range(11):
                    morph = step / 10.0
                    total = sum(self.layout(b, blades, target, morph, rnd)[1] for b in range(blades))
                    self.assertAlmostEqual(total, 0.42, delta=2.0e-6, msg=(blades, target, morph))

    def test_a_morph_moves_the_blades_continuously(self):
        for rnd in self.randoms[:10]:
            for blades, target in ((5, 3), (3, 1)):
                for b in range(blades):
                    before = self.layout(b, blades, target, 0.0, rnd)
                    for step in range(1, 101):
                        now = self.layout(b, blades, target, step / 100.0, rnd)
                        for x, y in zip(before, now):
                            self.assertLess(abs(x - y), 0.01)  # at most 1% of the card per 1% of morph
                        before = now

    def test_five_blades_unmorphed_are_test9s_tuft(self):
        # grass_vsh.glsl: centre = (b + 0.5 + (r0 - 0.5) * 0.5) / n, halfBase = 0.42 / n,
        # tip = centre + (r1 - 0.5) * 0.6 / n.
        for rnd in self.randoms:
            r0, r1 = rnd.c[0], rnd.c[1]
            for b in range(5):
                centre, half_base, tip = self.layout(b, 5, 5, 0.0, rnd)
                want_centre = f32(f32(f32(b + 0.5) + f32(f32(r0 - 0.5) * 0.5)) / 5.0)
                self.assertAlmostEqual(centre, want_centre, delta=1.0e-6)
                self.assertAlmostEqual(half_base, 0.42 / 5.0, delta=1.0e-7)
                self.assertAlmostEqual(tip, want_centre + (r1 - 0.5) * 0.6 / 5.0, delta=1.0e-6)
                # The near draw (5 blades, target 5) ignores the morph.
                self.assertEqual(self.layout(b, 5, 5, 0.7, rnd), (centre, half_base, tip))


class GrassLodCoordinate(unittest.TestCase):
    # (focal, minimum distance, distance, half width) -> GrassLodCoordinate, as in
    # oot3d_grass_switch_tests (LevelCoordinateSamples).
    SAMPLES = [(600.0, 800.0, 700.0, 1.4), (600.0, 800.0, 900.0, 1.4), (600.0, 800.0, 1150.0, 1.75),
               (600.0, 800.0, 1300.0, 1.4), (600.0, 800.0, 1500.0, 1.4), (600.0, 800.0, 6000.0, 1.0),
               (900.0, 800.0, 1500.0, 2.5)]

    @classmethod
    def setUpClass(cls):
        cls.program = common()

    def glsl(self, focal, minimum, distance, half_width):
        block = self.program.globals
        block["grass_lod_scale"] = Vec([f32(focal), f32(minimum), f32(2.0 / minimum), 0.0])
        block["grass_lod_px"] = Vec([f32(p) for p in PIXELS])
        return self.program.call("grass_lod_coordinate", f32(distance), f32(half_width))

    def test_glsl_and_the_cull_worker_agree(self):
        for sample in self.SAMPLES:
            self.assertAlmostEqual(self.glsl(*sample), cpp_coordinate(*sample), delta=1.0e-6, msg=sample)
        rng = random.Random(3)
        for _ in range(300):
            sample = (rng.uniform(300.0, 1500.0), 800.0, rng.uniform(1.0, 20000.0), rng.uniform(0.5, 6.0))
            self.assertAlmostEqual(self.glsl(*sample), cpp_coordinate(*sample), delta=1.0e-5, msg=sample)

    def test_near_the_camera_every_tuft_has_five_blades(self):
        for distance in (1.0, 300.0, 600.0, 799.0, 800.0):
            for half_width in (0.1, 1.0, 5.0):
                self.assertEqual(self.glsl(5000.0, 800.0, distance, half_width), 0.0)

    def test_the_coordinate_grows_with_distance(self):
        before = 0.0
        for step in range(1, 400):
            now = self.glsl(600.0, 800.0, step * 25.0, 1.4)
            self.assertGreaterEqual(now, before)
            before = now
        self.assertEqual(before, 2.0)


class GrassLodHash(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.program = common()

    def test_the_mix_is_lowbias32(self):
        for value in (0, 1, 2, 0x12345678, 0xFFFFFFFF, 0x9E3779B9):
            self.assertEqual(self.program.call("grass_mix_bits", value), lowbias32(value))

    def test_blade_randoms_are_in_unit_range_and_per_blade(self):
        rng = random.Random(5)
        sums = [0.0, 0.0, 0.0]
        count = 0
        for _ in range(300):
            seed = rng.getrandbits(32)
            seen = set()
            for b in range(5):
                values = self.program.call("grass_blade_random", seed, b).c
                bits = lowbias32((seed + b * 0x9E3779B9) & 0xFFFFFFFF)
                self.assertEqual(values, [(bits & 0x3FF) / 1024.0, ((bits >> 10) & 0x7FF) / 2048.0,
                                          (bits >> 21) / 2048.0])
                for i, v in enumerate(values):
                    self.assertGreaterEqual(v, 0.0)
                    self.assertLess(v, 1.0)
                    sums[i] += v
                count += 1
                seen.add(tuple(values))
            self.assertEqual(len(seen), 5)
        for total in sums:
            self.assertAlmostEqual(total / count, 0.5, delta=0.03)


class GrassLodVertexIndex(unittest.TestCase):
    def test_every_vertex_finds_its_tuft_and_corner(self):
        # grass_lod_vsh.glsl: index = uint((float(v) + 0.5) * (1 / (3 n))) in binary32; float(v)
        # and + 0.5 are exact (v < 2^23), the product of two binary32 values is exact in a
        # double, so one rounding to binary32 (array('f')) is the GPU's FMUL.
        for blades in (5, 3, 1):
            per = 3 * blades
            inverse = array.array("f", [1.0 / per])[0]
            vertices = 65536 * per
            products = array.array("f", ((v + 0.5) * inverse for v in range(vertices)))
            for v, product in enumerate(products):
                if int(product) != v // per:
                    self.fail(f"vertex {v} of {blades}-blade tufts: {int(product)} != {v // per}")


class GrassLodColour(unittest.TestCase):
    def test_root_and_tip_interpolated_give_test9s_colour(self):
        old = (GRASS / "grass_vsh.glsl").read_text()
        tuft = (GRASS / "grass_tuft_vsh.glsl").read_text()
        old_lines = "\n".join(re.search(rf"^\s*vec3 {name} = .*;$", old, re.M).group(0)
                              for name in ("authored", "fromGround", "colour"))
        new_lines = "\n".join(re.search(rf"^\s*vec3 {name} = .*;$", tuft, re.M).group(0) for name in ("root", "tip"))
        blocks = re.search(r"layout\(std140, binding = 1\) uniform GrassFrame \{.*?\};", old, re.S).group(0)
        text = blocks + f"""
vec3 old_colour(vec4 ground, float y) {{
{old_lines}
    return colour;
}}
vec3 new_colour(vec4 ground, float y) {{
    vec3 light = vec3(1.0);
{new_lines}
    return mix(root, tip, y);
}}
"""
        program = Program(text)
        rng = random.Random(9)
        for _ in range(200):
            program.globals["grass_root_color"] = Vec([f32(rng.random()) for _ in range(3)] + [f32(rng.random())])
            program.globals["grass_tip_color"] = Vec([f32(rng.random()) for _ in range(3)] + [0.0])
            program.globals["grass_brightness"] = Vec([f32(rng.uniform(0.5, 1.5)), f32(rng.uniform(0.5, 1.5)), 0.0, 0.0])
            ground = Vec([f32(rng.random()) for _ in range(4)])
            for y in (0.0, 0.7, f32(rng.uniform(0.7, 1.0)), 1.0):
                old_value = program.call("old_colour", ground, f32(y)).c
                new_value = program.call("new_colour", ground, f32(y)).c
                for a, b in zip(old_value, new_value):
                    self.assertAlmostEqual(a, b, delta=4.0e-7 * 255.0 / 255.0 + 1.0e-6)


# ---- Fine grass style (config/grass_style = fine; SWITCH_PORT.md "Grass style") ----
# TriAevum-Switch v1.0.3's grass (Gustavo Henrique Rocha: f0ce6d09, 0d83b373, 740353e4): the PC
# grass's curved blade (upstream TriAevum's grass_blade_shape.h and evaluate_wind) on deko3d.
# These are his checks of those shaders, on grass_fine_common.glsl and grass_lod_fine_vsh.glsl.

HEADER = REPO / "runtime/three_ds_recomp/include/fast/oot3d/grass_instance_stream.h"
PC_SHADERS = REPO / "runtime/three_ds_recomp/src/fast/oot3d/grass_shader_sources.cpp"
DKSH = REPO / "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_grass_dksh.h"
# Compiled shader snapshots: Default's six stages and the Fine tuft stage
# stay byte-for-byte unchanged; the Fine blade stages restore the PC's bend
# semantics (the behavioral tests below execute their geometry).
DKSH_SHA256 = {
    "kGrassVertexDksh": "27006cb106f7f78345165e0a50295092cb696dae8d93986867beb7b982d1e8e8",
    "kGrassFragmentDksh": "cb3481dc50bcddf327f9509fd5ba4bee3d5b9d56760221a7dfd3ed460623a21c",
    "kGrassFragmentDepthDksh": "ed7dd24aca8f7d53713542be961ebb8b09fd78bc2832368a0c6f01304db93997",
    "kGrassTuftVertexDksh": "aa14d25d5ba95deff730de302a9e5f39e58e6bb498103b4401283a9eca65cd4e",
    "kGrassLodFarVertexDksh": "05e5fc5f2fdd9e9c5a7594673f41909bbe7ad73c3a8bdd09851f3262def6208c",
    "kGrassLodNearVertexDksh": "ae73a414d53465f3b8383d1355ef43f775b8ef1b58f7151f21d26aa3c0b8f7da",
    "kGrassFineTuftVertexDksh": "2572010ab86109ce59b7c723b8d2756ca50e0945b0c1c7537b2f628ff12d713a",
    "kGrassFineLodFarVertexDksh": "9bba70472543d02ec911bee77488dc1f2c93e96307e40188fdb2fd7891c31749",
    "kGrassFineLodNearVertexDksh": "d63839950658f3883d8c8b3eabeff0ed0bd4690b2247f2e9994b5e560dba4e1c",
}


def fine():
    """grass_lod_common.glsl with grass_fine_common.glsl after it, as gen.py pastes them."""
    text = (GRASS / "grass_lod_common.glsl").read_text().replace("mat4 grass_position_to_clip;",
                                                                   "vec4 grass_position_to_clip[4];")
    return Program(text + (GRASS / "grass_fine_common.glsl").read_text())


def fine_segments(name, constant):
    """GRASS_<name>_SEGMENTS of grass_fine_common.glsl and kGrassFine<constant>BladeSegments of the C++."""
    shader = re.search(rf"const uint GRASS_{name}_SEGMENTS = (\d+)u;", (GRASS / "grass_fine_common.glsl").read_text())
    cpp = re.search(rf"kGrassFine{constant}BladeSegments = (\d+)U;", HEADER.read_text())
    return int(shader.group(1)), int(cpp.group(1))


def pc_preset_shape():
    """The PC preset's blade (graphics_settings_persistence.cpp, "Grass" "Appearance")."""
    text = (REPO / "runtime/three_ds_recomp/src/fast/oot3d/graphics_settings_persistence.cpp").read_text()
    grass = text[text.index('"Grass": {\n    "Appearance"'):]
    value = lambda name: float(re.search(rf'"{name}": ([-0-9.]+)', grass).group(1))
    return (value("BladeCurvature"), value("BladeDroop"), value("ShapeVariation"),
            value("BladeTwistDegrees") * math.pi / 180.0)


def pc_blade_shape(t, phase, signed_random, axis, shape):
    """grass_blade_shape of grass_blade_shape.h (the PC blade) with its random given."""
    angle = signed_random * shape[2] * math.pi
    c, s = math.cos(angle), math.sin(angle)
    direction = (c * axis[0] - s * axis[1], s * axis[0] + c * axis[1])
    side = (-direction[1], direction[0])
    curve = shape[0] * (1.0 + signed_random * shape[2])
    sway = 0.35 * shape[2] * math.sin(math.pi * t + phase) * t * t
    offset = [direction[i] * curve * t * t + side[i] * sway for i in range(2)]
    return (offset[0], t - shape[1] * t * t * t, offset[1]), shape[3] * signed_random * t * t


def pc_wind(position, phase, seconds, direction, strength, speed, spatial_scale, gust_strength,
            gust_frequency, turbulence, randomness, maximum_bend):
    """evaluate_wind of the PC's grass shader (grass_shader_sources.cpp), its records given."""
    lateral = (-direction[1], direction[0])
    spatial = (position[0] * direction[0] + position[2] * direction[1]) * 0.01 * spatial_scale
    random_phase = phase * min(max(randomness, 0.0), 1.0)
    primary = math.sin(seconds * speed + spatial + random_phase)
    gust = 0.5 + 0.5 * math.sin(seconds * gust_frequency * 6.28318530718 + spatial * 0.21 + random_phase * 0.37)
    turb = math.sin(seconds * (speed * 1.71 + 0.31) - position[0] * 0.017 + position[2] * 0.013 +
                    random_phase * 2.13)
    along = strength * (0.55 + primary * 0.30 + gust * gust_strength * 0.45)
    across = strength * turbulence * turb * 0.35
    bend = [direction[i] * along + lateral[i] * across for i in range(2)]
    length = math.hypot(*bend)
    if length > maximum_bend and length > 1.0e-6:
        bend = [b * maximum_bend / length for b in bend]
    return bend


class GrassFineStages(unittest.TestCase):
    """What gen.py compiled for Fine, and how the C++ draws it."""

    def test_compiled_stages_match_the_geometry_snapshots(self):
        text = DKSH.read_text()
        for name, digest in DKSH_SHA256.items():
            body = re.search(rf"inline constexpr uint8_t {name}\[\d+\] = \{{([^}}]*)\}}", text).group(1)
            data = bytes(int(b, 16) for b in re.findall(r"0x[0-9a-f]{2}", body))
            self.assertEqual(hashlib.sha256(data).hexdigest(), digest, name)

    def test_the_shader_and_the_draw_agree_on_the_segments(self):
        for name, constant in (("NEAR", "Near"), ("FAR", "Far")):
            shader, cpp = fine_segments(name, constant)
            self.assertEqual(shader, cpp)
            self.assertGreaterEqual(shader, 2)
        vsh = (GRASS / "grass_lod_fine_vsh.glsl").read_text()
        self.assertIn("const uint bladeVertices = 6u * GRASS_FAR_SEGMENTS - 3u;", vsh)
        self.assertIn("const uint bladeVertices = 6u * GRASS_NEAR_SEGMENTS - 3u;", vsh)
        self.assertIn('#include "grass_fine_common.glsl"', vsh)

    def test_every_vertex_finds_its_tuft_and_corner(self):
        # As GrassLodVertexIndex, for 6 x segments - 3 vertices per blade: 5, 3, 1 blades far, 5 near.
        near = 5 * (6 * fine_segments("NEAR", "Near")[0] - 3)
        far = 6 * fine_segments("FAR", "Far")[0] - 3
        for per in (5 * far, 3 * far, far, near):
            inverse = array.array("f", [1.0 / per])[0]
            products = array.array("f", ((v + 0.5) * inverse for v in range(65536 * per)))
            for v, product in enumerate(products):
                if int(product) != v // per:
                    self.fail(f"vertex {v} of {per}-vertex tufts: {int(product)} != {v // per}")

    def test_the_default_draw_keeps_its_straight_blades(self):
        vsh = (GRASS / "grass_lod_vsh.glsl").read_text()
        self.assertIn("uint blade = local / 3u;", vsh)
        self.assertNotIn("grass_fine_common", vsh)
        tuft = (GRASS / "grass_tuft_vsh.glsl").read_text()
        self.assertRegex(tuft, r"#ifdef GRASS_FINE\s+vec2 bend = grass_wind_bend\(base, phase\);\s+#else\s+"
                               r"float along = dot\(base\.xz, grass_wind\.xy\)")


class GrassFineBlade(unittest.TestCase):
    """The near draw's single blades and the tufts' blades of the Fine style."""

    @classmethod
    def setUpClass(cls):
        cls.program = fine()
        cls.segments = fine_segments("NEAR", "Near")[0]

    def row_side(self, k, segments):
        return tuple(self.program.call("grass_row_side", k, segments).c)

    def test_the_vertices_cover_every_segment_once(self):
        for segments in (self.segments, fine_segments("FAR", "Far")[0]):
            with self.subTest(segments=segments):
                self.check_rows(segments)
        for k in range(6 * self.segments - 3):
            self.assertEqual(tuple(self.program.call("grass_near_row_side", k).c), self.row_side(k, self.segments))

    def check_rows(self, segments):
        per = 6 * segments - 3
        rows = [r / segments for r in range(segments + 1)]
        triangles = []
        for first in range(0, per, 3):
            corners = [self.row_side(first + c, segments) for c in range(3)]
            for t, side in corners:
                self.assertAlmostEqual(t, min(rows, key=lambda r: abs(r - t)), delta=1.0e-6)
                self.assertIn(side, (-1.0, 0.0, 1.0))
            (t0, s0), (t1, s1), (t2, s2) = corners
            area = (s1 - s0) * (t2 - t0) - (s2 - s0) * (t1 - t0)
            self.assertGreater(abs(area), 1.0e-6)
            triangles.append((corners, area))
        self.assertEqual(len({area > 0 for _, area in triangles}), 1, "mixed winding")
        covered = [0.0] * segments
        for corners, area in triangles:
            covered[round(min(t for t, _ in corners) * segments)] += abs(area) / 2.0
        for index, value in enumerate(covered):
            want = 2.0 / segments if index < segments - 1 else 1.0 / segments
            self.assertAlmostEqual(value, want, delta=1.0e-6, msg=index)
        tips = [c for corners, _ in triangles for c in corners if c[0] == 1.0]
        self.assertTrue(tips)
        self.assertTrue(all(side == 0.0 for _, side in tips))

    def test_the_shape_is_the_pc_preset(self):
        source = (GRASS / "grass_fine_common.glsl").read_text()
        got = [float(v) for v in re.search(r"const vec4 GRASS_NEAR_SHAPE = vec4\(([^)]*)\);", source)
               .group(1).split(",")]
        for a, b in zip(got, pc_preset_shape()):
            self.assertAlmostEqual(a, b, delta=1.0e-5)

    def test_the_curve_is_the_pc_blades(self):
        shape = pc_preset_shape()
        rng = random.Random(14)
        for _ in range(300):
            t = f32(rng.choice([0.0, 1.0 / 3.0, 2.0 / 3.0, 1.0, rng.random()]))
            phase = f32(rng.uniform(0.0, 6.2831853))
            signed_random = f32(rng.uniform(-1.0, 1.0))
            angle = rng.uniform(0.0, 2.0 * math.pi)
            axis = (f32(math.cos(angle)), f32(math.sin(angle)))
            want, want_twist = pc_blade_shape(t, phase, signed_random, axis, shape)
            got = self.program.call("grass_near_blade_shape", t, phase, signed_random, Vec(list(axis))).c
            for a, b in zip(got, want):
                self.assertAlmostEqual(a, b, delta=2.0e-5)
            self.assertAlmostEqual(self.program.call("grass_near_twist", t, signed_random), want_twist, delta=2.0e-5)

    def test_root_and_tip_are_the_pc_blade_ends(self):
        shape = pc_preset_shape()
        rng = random.Random(15)
        for _ in range(200):
            root = Vec([f32(rng.uniform(-500, 500)), f32(rng.uniform(-50, 50)), f32(rng.uniform(-500, 500))])
            angle = rng.uniform(0.0, 2.0 * math.pi)
            facing = (f32(math.cos(angle)), f32(math.sin(angle)))
            half_width, height = f32(rng.uniform(1.0, 2.0)), f32(rng.uniform(10.0, 30.0))
            lean = (f32(rng.uniform(-0.4, 0.4)), f32(rng.uniform(-0.4, 0.4)))
            phase, signed_random = f32(rng.uniform(0.0, 6.28)), f32(rng.uniform(-1.0, 1.0))
            args = (root, Vec(list(facing)), half_width, height, Vec(list(lean)), phase, signed_random)
            for side in (-1.0, 1.0):
                got = self.program.call("grass_near_blade_point", *args, 0.0, side).c
                want = [root.c[0] + facing[0] * side * 1.32 * half_width, root.c[1],
                        root.c[2] + facing[1] * side * 1.32 * half_width]
                for a, b in zip(got, want):
                    self.assertAlmostEqual(a, b, delta=1.0e-3)
            curve, _ = pc_blade_shape(1.0, phase, signed_random, facing, shape)
            got = self.program.call("grass_near_blade_point", *args, 1.0, 0.0).c
            want = [root.c[0] + (lean[0] + curve[0]) * height,
                    root.c[1] + height * curve[1],
                    root.c[2] + (lean[1] + curve[2]) * height]
            for a, b in zip(got, want):
                self.assertAlmostEqual(a, b, delta=1.0e-3)

    def test_a_tuft_blade_is_the_pc_curve_on_its_card(self):
        droop = pc_preset_shape()[1]
        rng = random.Random(16)
        for _ in range(200):
            centre, half_base, tip = f32(rng.random()), f32(rng.uniform(0.0, 0.1)), f32(rng.random())
            tip_y, curve = f32(rng.uniform(0.7, 1.0)), f32(rng.uniform(-0.5, 0.5))
            t = f32(rng.choice([0.0, 0.5, 1.0 / 3.0, 2.0 / 3.0, 1.0, rng.random()]))
            for side in (-1.0, 0.0, 1.0):
                got = self.program.call("grass_tuft_xy", centre, half_base, tip, tip_y, curve, t, side, 0.0).c
                width = 0.0 if t >= 1.0 else 1.0 - 0.75 * t
                self.assertAlmostEqual(got[0], centre + (tip - centre) * t + curve * t * t + side * half_base * width,
                                       delta=2.0e-6)
                self.assertAlmostEqual(got[1], tip_y * (t - droop * t * t * t), delta=2.0e-6)

    def test_the_screen_space_tip_floor_keeps_far_tips_one_pixel_wide(self):
        # grass_lod_scale.w (GrassLodUniforms.Scale[3], 1.0 in the draws):
        # the near blade's widthFactor clamps to floorPx x eye distance /
        # focal, in world units over 1.32 x halfWidth, capped at the root's
        # own width. With w = 0 (every host test) the PC taper is exact.
        root = Vec([0.0, 0.0, 0.0])
        facing = Vec([1.0, 0.0])
        self.program.globals["grass_eye"] = Vec([0.0, 0.0, -1000.0, 0.0])
        self.program.globals["grass_lod_scale"] = Vec([600.0, 800.0, 1.0 / 400.0, 1.0])
        half_width, height = 1.8, 10.0
        for t in (0.5, 0.9, 1.0):
            # side = 1 minus side = 0 is the half width at that height.
            wide = self.program.call("grass_near_blade_point", root, facing, half_width, height,
                                     Vec([0.0, 0.0]), 0.7, -0.3, f32(t), 1.0).c
            spine = self.program.call("grass_near_blade_point", root, facing, half_width, height,
                                      Vec([0.0, 0.0]), 0.7, -0.3, f32(t), 0.0).c
            got = math.hypot(wide[0] - spine[0], wide[2] - spine[2])
            # eye distance 1000, focal 600, floor 1 px: world half width >=
            # 1000 / 600 = 1.667, natural 1.32 x 1.8 x (1 - 0.75 t) below it
            # for t > ~0.3: the floor holds all three heights.
            self.assertGreaterEqual(got, 1000.0 / 600.0 - 1.0e-3, t)
            self.assertLessEqual(got, 1.32 * half_width + 1.0e-3, t)  # capped at the root
        # w = 0: the PC taper exactly (the tests above run with this).
        self.program.globals["grass_lod_scale"] = Vec([600.0, 800.0, 1.0 / 400.0, 0.0])
        wide = self.program.call("grass_near_blade_point", root, facing, half_width, height,
                                 Vec([0.0, 0.0]), 0.7, -0.3, f32(0.5), 1.0).c
        spine = self.program.call("grass_near_blade_point", root, facing, half_width, height,
                                  Vec([0.0, 0.0]), 0.7, -0.3, f32(0.5), 0.0).c
        natural = 1.32 * half_width * (1.0 - 0.75 * 0.5)
        self.assertAlmostEqual(math.hypot(wide[0] - spine[0], wide[2] - spine[2]), natural, delta=1.0e-3)

    def test_the_far_card_tip_floor_keeps_card_tips_one_pixel_wide(self):
        # The same rule on a tuft card's blade (grass_tuft_xy's tipFloor,
        # computed by grass_lod_fine_vsh.glsl as floorPx x distance / (focal
        # x cardWidth x halfBase)): the side term's world half width is
        # cardWidth x halfBase x width. tipFloor 0 keeps the PC taper (the
        # test above); at the tip the width holds at tipFloor, never above 1.
        centre, half_base, tip, tip_y, curve = 0.5, 0.084, 0.62, 0.9, 0.2
        for tip_floor in (0.0, 0.35):
            tip_row = self.program.call("grass_tuft_xy", centre, half_base, tip, tip_y, curve, f32(1.0), 1.0,
                                        f32(tip_floor)).c
            tip_spine = self.program.call("grass_tuft_xy", centre, half_base, tip, tip_y, curve, f32(1.0), 0.0,
                                          f32(tip_floor)).c
            width = tip_row[0] - tip_spine[0]  # half_base x width
            if tip_floor == 0.0:
                self.assertAlmostEqual(width, 0.0, delta=2.0e-6)
            else:
                self.assertAlmostEqual(width, half_base * tip_floor, delta=2.0e-6)
            # The floor never widens past the blade's own root (width <= 1).
            self.assertLessEqual(width, half_base + 2.0e-6)
        # A tipFloor above 1 (a card farther than its own width is one pixel)
        # pins the whole side term at the root width, not past it.
        wide = self.program.call("grass_tuft_xy", centre, half_base, tip, tip_y, curve, f32(0.5), 1.0, 3.0).c
        spine = self.program.call("grass_tuft_xy", centre, half_base, tip, tip_y, curve, f32(0.5), 0.0, 3.0).c
        self.assertAlmostEqual(wide[0] - spine[0], half_base * 1.0, delta=2.0e-6)

    def test_collision_bend_keeps_every_near_row_above_its_root(self):
        # One collider contributes 1.5 at its centre; the stream's jitter
        # can add another 0.175 on either axis. The old extra sag made the
        # tip -0.025 * height even with (1.5, 0), below the opaque ground.
        root = Vec([0.0, 0.0, 0.0])
        facing = Vec([1.0, 0.0])
        for height in (3.84, 6.255):  # Fine's actual generated height range
            for lean in ((1.5, 0.0), (1.675, 0.175), (-0.175, -1.675)):
                for k in range(6 * self.segments - 3):
                    t, side = self.row_side(k, self.segments)
                    args = (root, facing, 0.9, f32(height), Vec(list(lean)), 0.7, -0.3, t, side)
                    point = self.program.call("grass_near_blade_point", *args).c
                    unbent = self.program.call("grass_near_blade_point", *args[:4], Vec([0.0, 0.0]),
                                                *args[5:]).c
                    self.assertGreaterEqual(point[1], 0.0, (height, lean, k))
                    self.assertEqual(point[1], unbent[1], "the PC bend must not add vertical sag")
                    for component, bend in ((0, lean[0]), (2, lean[1])):
                        displacement = bend * height * t * (0.65 + 0.35 * t)
                        self.assertAlmostEqual(point[component] - unbent[component], displacement, delta=3e-6)

    def test_tuft_collision_uses_the_row_not_the_drooped_height(self):
        # Execute the consumer's position expressions, not a second copy of
        # them. In particular y is the PC's drooped height, not the bend's t.
        shader = (GRASS / "grass_lod_fine_vsh.glsl").read_text()
        position = re.search(r"    vec3 position = .*?(?=    vec3 colour =)", shader, re.S).group(0)
        source = (GRASS / "grass_fine_common.glsl").read_text() + """
vec3 test_tuft_position(vec3 base, vec2 sideHalf, float height, float x, float y,
                        vec2 bend, vec2 rowSide) {
""" + position + """
    return position;
}
"""
        program = Program(source)
        for segments in (self.segments, fine_segments("FAR", "Far")[0]):
            for top in (0.85, 1.15):
                for k in range(6 * segments - 3):
                    t, side = self.row_side(k, segments)
                    x, y = self.program.call("grass_tuft_xy", 0.5, 0.084, 0.5, top, 0.2, t, side, 0.0).c
                    point = program.call("test_tuft_position", Vec([0.0, 0.0, 0.0]), Vec([4.5, 0.0]),
                                         6.255, x, y, Vec([0.0, 1.6]), Vec([t, side])).c
                    self.assertGreaterEqual(point[1], 0.0, (segments, top, k))
                    self.assertAlmostEqual(point[1], 6.255 * y, delta=1e-6)
                    self.assertAlmostEqual(point[2], 1.6 * 6.255 * t * (0.65 + 0.35 * t), delta=3e-6)


class GrassFineMotion(unittest.TestCase):
    """The Fine tufts move and stand as the PC's blades."""

    @classmethod
    def setUpClass(cls):
        cls.program = fine()

    def test_the_tuft_wind_is_the_pcs(self):
        self.assertIn("(0.55 + primary * 0.30 +", PC_SHADERS.read_text(), "the PC's wind moved")
        rng = random.Random(13)
        for _ in range(300):
            angle = rng.uniform(0.0, 2.0 * math.pi)
            direction = (f32(math.cos(angle)), f32(math.sin(angle)))
            strength, speed, spatial = rng.uniform(0.0, 1.5), rng.uniform(0.2, 3.0), rng.uniform(0.2, 2.0)
            gust_strength, gust_frequency = rng.uniform(0.0, 1.0), rng.uniform(0.05, 1.0)
            turbulence, randomness, maximum_bend = rng.uniform(0.0, 1.0), rng.uniform(0.0, 1.2), rng.uniform(0.3, 2.0)
            seconds = rng.uniform(0.0, 600.0)
            position = [f32(rng.uniform(-3000.0, 3000.0)) for _ in range(3)]
            phase = f32(rng.uniform(0.0, 6.2831853))
            g = self.program.globals
            g["grass_wind"] = Vec([direction[0], direction[1], f32(strength), f32(seconds)])
            g["grass_wind_detail"] = Vec([f32(speed), f32(spatial), f32(gust_strength), f32(gust_frequency)])
            g["grass_shape"] = Vec([5.0, 1.0, f32(maximum_bend), 1.0])
            g["grass_tip_color"] = Vec([0.0, 0.0, 0.0, f32(turbulence)])
            g["grass_brightness"] = Vec([1.0, 1.0, f32(randomness), 0.0])
            got = self.program.call("grass_wind_bend", Vec(position), phase).c
            want = pc_wind(position, phase, f32(seconds), direction, f32(strength), f32(speed), f32(spatial),
                           f32(gust_strength), f32(gust_frequency), f32(turbulence), f32(randomness),
                           f32(maximum_bend))
            for a, b in zip(got, want):
                self.assertAlmostEqual(a, b, delta=2.0e-3)

    def test_the_frame_sends_its_terms(self):
        frame = (REPO / "runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_grass.cpp").read_text()
        self.assertRegex(frame, r"frame\.TipColor = \{[^}]*settings\.WindTurbulence\}")
        self.assertRegex(frame, r"frame\.Brightness = \{[^}]*settings\.WindRandomness,")

    def test_a_blade_bends_along_the_pcs_profile_and_is_the_tufts_height(self):
        self.assertIsNotNone(re.search(r"float bend_factor =\s*height_factor \* \(0\.65 \+ 0\.35 \* height_factor\);",
                                       PC_SHADERS.read_text()), "the PC's bend profile moved")
        for t in (0.0, 0.25, 0.5, 0.75, 1.0):
            self.assertAlmostEqual(self.program.call("grass_bend_profile", f32(t)), t * (0.65 + 0.35 * t), delta=1e-6)
        tops = [self.program.call("grass_blade_top", f32((i + 0.5) / 1000.0)) for i in range(1000)]
        self.assertAlmostEqual(sum(tops) / len(tops), 1.0, delta=1e-4)
        lod = (GRASS / "grass_lod_fine_vsh.glsl").read_text()
        self.assertIn("position.xz += bend * (height * grass_bend_profile(rowSide.x));", lod)
        self.assertEqual(lod.count("grass_blade_top(random.z)"), 2, "the tuft's card and the single blade")


if __name__ == "__main__":
    unittest.main()
