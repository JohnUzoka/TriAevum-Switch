// "Fine" grass style (config/grass_style = fine; SWITCH_PORT.md "Grass
// style"): the PC grass's blade (upstream TriAevum's grass_blade_shape.h, its
// preset's shape and evaluate_wind) as Gustavo Henrique Rocha ported it to
// deko3d in TriAevum-Switch v1.0.3 (f0ce6d09, 0d83b373, 740353e4); his code,
// with the PC bend semantics restored. Pasted after grass_lod_common.glsl by grass_lod_fine_vsh.glsl
// and grass_tuft_vsh.glsl (GRASS_FINE); the default style never includes it.

// The near draw's single blades (GRASS_LOD_NEAR) are the PC's curved blade
// (grass_blade_shape.h) in GRASS_NEAR_SEGMENTS segments, with the PC preset's
// shape (graphics_settings_persistence.cpp, "Grass" "Appearance"): curvature,
// droop, variation, twist in radians (141 degrees). kGrassFineNearBladeSegments
// in grass_instance_stream.h is the same count (test_grass_lod.py).
const uint GRASS_NEAR_SEGMENTS = 3u;
const vec4 GRASS_NEAR_SHAPE = vec4(0.64, 0.35, 0.38, 2.4609142);
// The far draws' tuft blades: the same curve on the card in fewer segments
// (kGrassFineFarBladeSegments in grass_instance_stream.h).
const uint GRASS_FAR_SEGMENTS = 2u;

// Vertex k (0 .. 6 x count - 4) of a blade in `count` segments: its height
// along the blade (0..1) and its side (-1, 1; 0 at the tip). Every segment
// but the last is two triangles (row r left, r right, r+1 left; r+1 left,
// r right, r+1 right), the last one a triangle to the tip.
vec2 grass_row_side(uint k, uint count) {
    uint quads = count - 1u;
    float segments = float(count);
    if (k >= 6u * quads) {
        uint c = k - 6u * quads;
        if (c == 2u) return vec2(1.0, 0.0);
        return vec2(float(quads) / segments, c == 0u ? -1.0 : 1.0);
    }
    uint quad = k / 6u;
    uint q = k - quad * 6u;
    float up = (q == 2u || q == 3u || q == 5u) ? 1.0 : 0.0;
    float side = (q == 0u || q == 2u || q == 3u) ? -1.0 : 1.0;
    return vec2((float(quad) + up) / segments, side);
}

vec2 grass_near_row_side(uint k) {
    return grass_row_side(k, GRASS_NEAR_SEGMENTS);
}

// grass_blade_shape of grass_blade_shape.h without its sin hash: the blade's
// own random in [-1, 1] comes in. The offset of the point at height t from
// the root, in blade heights.
vec3 grass_near_blade_shape(float t, float phase, float signedRandom, vec2 rootAxis) {
    vec4 shape = GRASS_NEAR_SHAPE;
    float angle = signedRandom * shape.z * 3.14159265;
    float c = cos(angle);
    float s = sin(angle);
    vec2 direction = vec2(c * rootAxis.x - s * rootAxis.y, s * rootAxis.x + c * rootAxis.y);
    vec2 side = vec2(-direction.y, direction.x);
    float curve = shape.x * (1.0 + signedRandom * shape.z);
    vec2 offset = direction * (curve * t * t);
    offset += side * (0.35 * shape.z * sin(3.14159265 * t + phase) * t * t);
    return vec3(offset.x, t - shape.y * t * t * t, offset.y);
}

// How far up the blade a bend reaches at height t (0..1): the PC's
// bend_factor (grass_shader_sources.cpp).
float grass_bend_profile(float t) {
    return t * (0.65 + 0.35 * t);
}

// A tuft blade's height, of the tuft's, from its random r in [0, 1): the
// tuft's height on average (a PC blade is its anchor's height), +-15%.
float grass_blade_top(float r) {
    return 0.85 + 0.3 * r;
}

// The PC's evaluate_wind (grass_shader_sources.cpp) for a tuft at `base`
// with its phase: a 0.55 lean along the wind plus the wave and the gust, a
// lateral turbulence, the phase scaled by the randomness, at most the
// maximum bend. Colliders add to it in the tuft pass.
vec2 grass_wind_bend(vec3 base, float phase) {
    vec2 direction = grass_wind.xy;
    vec2 lateral = vec2(-direction.y, direction.x);
    float spatial = dot(base.xz, direction) * 0.01 * grass_wind_detail.y;
    float randomPhase = phase * clamp(grass_brightness.z, 0.0, 1.0);
    float primary = sin(grass_wind.w * grass_wind_detail.x + spatial + randomPhase);
    float gust = 0.5 + 0.5 * sin(grass_wind.w * grass_wind_detail.w * 6.2831853 + spatial * 0.21 + randomPhase * 0.37);
    float turbulence = sin(grass_wind.w * (grass_wind_detail.x * 1.71 + 0.31) - base.x * 0.017 + base.z * 0.013 +
                           randomPhase * 2.13);
    float along = grass_wind.z * (0.55 + primary * 0.30 + gust * grass_wind_detail.z * 0.45);
    float across = grass_wind.z * grass_tip_color.w * turbulence * 0.35;
    vec2 bend = direction * along + lateral * across;
    float bendLength = length(bend);
    if (bendLength > grass_shape.z && bendLength > 1.0e-6) bend *= grass_shape.z / bendLength;
    return bend;
}

// grass_blade_shape's twist: how far the blade's width axis turns at height t.
float grass_near_twist(float t, float signedRandom) {
    return GRASS_NEAR_SHAPE.w * signedRandom * t * t;
}

// A single blade's point at height t and side: the PC curve supplies the
// droop; wind and interactions displace xz only, as grass_blade_position in
// grass_shader_sources.cpp. Do not add test.9's straight-blade vertical sag:
// together with the curve's droop it pushes collided tips below their root.
vec3 grass_near_blade_point(vec3 root, vec2 facing, float halfWidth, float height, vec2 lean,
                            float phase, float signedRandom, float t, float side) {
    vec3 position = root + grass_near_blade_shape(t, phase, signedRandom, facing) * height;
    position.xz += lean * (height * grass_bend_profile(t));
    float twist = grass_near_twist(t, signedRandom);
    float c = cos(twist);
    float s = sin(twist);
    vec2 across = vec2(c * facing.x - s * facing.y, s * facing.x + c * facing.y);
    float widthFactor = t >= 1.0 ? 0.0 : 1.0 - 0.75 * t;
    // The screen-space tip floor (grass_lod_scale.w, px on a 1200x720
    // target, 0 = off): a blade never narrows below one pixel of its own
    // projected width, so far tips stay solid instead of dashing between
    // pixels (no AA in this backend; the user, 12/21, on the curved style).
    // max(), not clamp(): past the blade's base distance (whole blade under
    // a pixel) the floor stands above 1.0, and GLSL clamp with min > max is
    // undefined; min(..., 1.0) then keeps the blade its root width instead of
    // inflating it.
    float floorPx = grass_lod_scale.w;
    if (floorPx > 0.0) {
        float d = length(grass_eye.xyz - root);
        float worldFloor = floorPx * max(d, 1.0) / max(grass_lod_scale.x, 1.0);
        widthFactor = max(widthFactor, worldFloor / (1.32 * halfWidth));
    }
    widthFactor = min(widthFactor, 1.0);
    position.xz += across * (1.32 * halfWidth * widthFactor * side);
    return position;
}

// A tuft's blade on its card at height t (0..1) and side: the root at
// grass_lod_blade's triangle corners (centre -+ half base), then the PC blade
// seen on the card: the centre line to the tip bent sideways by `curve` t^2
// (card widths), the height drooping (t - droop t^3, of tipY), the width
// narrowing as the PC's (1 - 0.75 t, none at the tip). Card x and height y.
// `tipFloor`: the same screen-space tip floor in card units (world floor
// divided by the blade's card half width, 2 x halfBase x |card half|; 0 =
// off), the caller's grass_lod_scale.w with this blade's own distance and
// sideHalf; at t = 1 the tip keeps that width instead of nothing, the far
// cards' tips staying solid at the cost of 1 px of overlap on the card.
vec2 grass_tuft_xy(float centre, float halfBase, float tip, float tipY, float curve, float t, float side,
                   float tipFloor) {
    float width = t >= 1.0 ? 0.0 : 1.0 - 0.75 * t;
    if (tipFloor > 0.0) width = min(max(width, tipFloor), 1.0);
    float x = mix(centre, tip, t) + curve * t * t + side * halfBase * width;
    return vec2(x, tipY * (t - GRASS_NEAR_SHAPE.y * t * t * t));
}
