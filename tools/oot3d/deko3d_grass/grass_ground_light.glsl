// The placement's uniform block and the light of the ground under a tuft,
// shared by grass_vsh.glsl and grass_lod_common.glsl (SWITCH_PORT.md "Grass
// takes the ground's light"). gen.py pastes it where a program includes it.

// Per placement (the source draw): GrassPlacementUniforms in gfx_deko3d_grass.cpp.
layout(std140, binding = 0) uniform GrassPlacement {
    mat4 grass_position_to_clip;   // world -> PICA clip of the source draw
    vec4 grass_depth;              // scale, offset, w-buffer, explicit depth
    vec4 grass_fog_color;          // rgb, mode (0 off, 1 regular, 2 flipped)
    vec4 grass_fog_lut[64];        // 128 (value, delta) pairs
    vec4 grass_eye;                // xyz eye; w unused
    // GrassGroundLighting (grass_shading_environment.h), all in world space.
    vec4 grass_ground_base;        // light without a direction; w = light count
    vec4 grass_ground_vector[11];  // toward the light, or its position; w = radius (0: directional)
    vec4 grass_ground_color[11];   // rgb, w = the most N.L counts for
    vec4 grass_ground_rim;         // intensity, sharpness, source (1 own, 2 the lights), coverage
    vec4 grass_ground_rim_color;   // rgb; w = the ground material's colour scale
    vec4 grass_ground_rim_direction; // xyz
    vec4 grass_ground_view_axis;   // xyz: the camera's view axis
};

// The ground's own light (pica_surface_primary of gfx_deko3d_lighting.cpp, or
// the game's vertex light with "Lighting" native) at a tuft's base, before
// the ground's vertex colour: that one is in the tuft's stored colour.
vec3 grass_ground_light(vec3 position, vec3 normal) {
    vec3 total = grass_ground_base.rgb;
    vec3 view = vec3(0.0);
    float fresnel = 0.0;
    if (grass_ground_rim.x > 0.0) {
        view = normalize(grass_eye.xyz - position);
        fresnel = grass_ground_rim.x * pow(clamp(1.0 - abs(dot(normal, view)), 0.0, 1.0), grass_ground_rim.y);
        if (grass_ground_rim.z < 1.5) {
            float axis = dot(normal, grass_ground_view_axis.xyz);
            float side = dot(normal, grass_ground_rim_direction.xyz) * inversesqrt(max(1.0 - axis * axis, 1.0e-4));
            total += grass_ground_rim_color.rgb * (fresnel * mix(smoothstep(-0.25, 0.75, side), 1.0, grass_ground_rim.w));
        }
    }
    int count = int(grass_ground_base.w);
    for (int i = 0; i < 11; ++i) {
        if (i >= count) break;
        vec4 source = grass_ground_vector[i];
        vec3 direction = source.xyz;
        float strength = 1.0;
        if (source.w > 0.0) {
            vec3 delta = source.xyz - position;
            float squared = dot(delta, delta);
            direction = delta * inversesqrt(max(squared, 1.0e-6));
            strength = max(0.0, 1.0 - squared / (source.w * source.w));
        }
        float facing = dot(normal, direction);
        float diffuse = clamp(facing, 0.0, grass_ground_color[i].w);
        if (grass_ground_rim.z > 1.5) {
            diffuse += fresnel * smoothstep(-0.25, 0.5, -dot(direction, view)) * clamp((facing + 0.5) / 1.5, 0.0, 1.0);
        }
        total += grass_ground_color[i].rgb * (diffuse * strength);
    }
    return total;
}

// A tuft's colour at its root or tip: `authored` and the ground's colour
// (rgb: texture x vertex colour; a: the vertex colour's brightness) under
// that light, saturating where the ground's own does (its light times vertex
// colour at 1, then the material's scale).
vec3 grass_ground_tint(vec3 authored, vec4 ground, float brightness, float influence, vec3 light) {
    vec3 lit = min(light * ground.a, vec3(1.0));
    vec3 colour = mix(authored * lit, ground.rgb * brightness * (lit / max(ground.a, 1.0 / 255.0)), influence);
    return min(colour * grass_ground_rim_color.w, vec3(1.0));
}
