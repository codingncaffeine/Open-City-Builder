// The built-in visual effects' fragment body (phase 21, render/gd/ViewEffects.h), shared by both drivers: the OpenGL driver
// compiles it at run time after its own header, the Vulkan driver's fx.frag includes it. The header declares uScene (a copy
// of the frame), uDepth (the frame's depth), uBloom (bloom.glsl's blurred glow, a quarter of the frame's size), P0..P3
// (ViewEffectParams), fragColor and ROWS_UP (1.0 where gl_FragCoord counts rows upward, OpenGL; -1.0 where downward, Vulkan). gl_FragCoord addresses the frame target
// directly in both (bottom-up rows with OpenGL's bottom-left origin, top-down rows with Vulkan's top-left one), and every
// neighborhood below is symmetric, so the one body serves both.
vec3 sceneAt(vec2 uv) { return texture(uScene, uv).rgb; }
// The frame's depth; with anti-aliasing (DEPTH_MULTISAMPLE: uDepth is a sampler2DMS) the first sample of the pixel.
#ifdef DEPTH_MULTISAMPLE
float depthAt(vec2 uv) {
    ivec2 size = textureSize(uDepth);
    return texelFetch(uDepth, clamp(ivec2(uv * vec2(size)), ivec2(0), size - 1), 0).r;
}
#else
float depthAt(vec2 uv) { return texture(uDepth, uv).r; }
#endif

// The view distance of a depth-buffer value, from the projection's z and w rows (ortho or perspective alike).
float viewDistance(float depth) {
    float ndc = depth * 2.0 - 1.0;
    return abs((P1.y - P1.w * ndc) / (P1.z * ndc - P1.x));
}

// Ambient occlusion from the depth buffer, after the unsharp masking of the depth (Luft, Colditz and Deussen 2006), in pairs: a
// pixel is compared with the mean of two opposite neighbors, which cancels any plane (the ground slopes across the screen under
// the tilted camera), so only a crease, a pixel farther than the surface around it, is shaded, in proportion to the depth of
// the crease against the neighborhood's size in the world. A pair with a neighbor far in front (a tall tree over the ground
// beside it) does not count, so there is no halo. Background (depth 1) neither shades nor is shaded.
// A model (the frame's alpha is 0, gd::DrawMark) is a picture on a few plain boxes, and the corners between the boxes are not where
// the picture has its own: a pair counts only where a model meets something else.
float occlusion(vec2 uv, vec2 texel) {
    float d0 = depthAt(uv);
    if (d0 >= 0.99999) return 0.0;
    float z0 = viewDistance(d0);
    // world size of one pixel at this distance: perspective (w row = -z) scales with the distance, ortho does not
    float worldPerPixel = 2.0 / (abs(P2.x) * P0.w) * (abs(P1.z) > 0.5 ? z0 : 1.0);
    float radius = P2.y;
    float range = radius * worldPerPixel;   // the neighborhood's size in the world
    bool model = texture(uScene, uv).a < 0.5;
    float sum = 0.0;
    for (int i = 0; i < 8; ++i) {
        float t = (float(i) + 0.5) / 8.0;
        float r = mix(1.5, radius, sqrt(t));
        float a = float(i) * 2.39996323;   // the golden angle
        vec2 o = vec2(cos(a), ROWS_UP * sin(a)) * r * texel;   // the same neighbors whichever way the API counts rows
        float da = depthAt(uv + o), db = depthAt(uv - o);
        if (da >= 0.99999 || db >= 0.99999) continue;
        if (model && texture(uScene, uv + o).a < 0.5 && texture(uScene, uv - o).a < 0.5) continue;
        float za = viewDistance(da), zb = viewDistance(db);
        float crease = z0 - 0.5 * (za + zb);                 // > 0: the pixel lies behind the surface around it
        float front = max(z0 - za, z0 - zb);                 // the nearer neighbor's lead
        // a crease shallower than a tenth of the neighborhood is the ground's own layers (lots and overlays drawn a little
        // above the terrain), not a corner
        sum += clamp((crease - 0.1 * range) / (0.25 * range), 0.0, 1.0) * (1.0 - smoothstep(range, 2.5 * range, front));
    }
    return sum / 8.0;
}

// Contrast-adaptive sharpening: the cross of four neighbors pulled away from the pixel, weighted less where the
// neighborhood's contrast is already high (no halos on hard edges, more detail where it is flat).
vec3 sharpened(vec2 uv, vec2 texel, vec3 c) {
    vec3 n = sceneAt(uv + vec2(0.0, texel.y)), s = sceneAt(uv - vec2(0.0, texel.y));
    vec3 e = sceneAt(uv + vec2(texel.x, 0.0)), w = sceneAt(uv - vec2(texel.x, 0.0));
    vec3 lo = min(min(min(n, s), min(e, w)), c), hi = max(max(max(n, s), max(e, w)), c);
    vec3 amount = sqrt(clamp(min(lo, 1.0 - hi) / max(hi, vec3(1e-4)), 0.0, 1.0));
    vec3 weight = amount * (-1.0 / mix(8.0, 5.0, P2.w));
    return clamp((c + (n + s + e + w) * weight) / (1.0 + 4.0 * weight), 0.0, 1.0);
}

// A gentle grade: a little more contrast around the city's typical mid-dark tones (so the whole picture does not darken),
// vibrance (more saturation where there is little), a touch warmer.
vec3 graded(vec3 c) {
    vec3 g = (c - 0.3) * 1.08 + 0.3;
    float luma = dot(g, vec3(0.299, 0.587, 0.114));
    float sat = max(max(g.r, g.g), g.b) - min(min(g.r, g.g), g.b);
    g = mix(vec3(luma), g, 1.0 + 0.3 * (1.0 - sat));
    g *= vec3(1.035, 1.0, 0.965);
    return clamp(mix(c, g, P3.x), 0.0, 1.0);
}

void main() {
    vec2 texel = P0.xy;
    vec2 uv = gl_FragCoord.xy * texel;
    int flags = int(P0.z + 0.5);
    vec4 scene = texture(uScene, uv);
    vec3 c = scene.rgb;
    if ((flags & 2) != 0) c = sharpened(uv, texel, c);
    if ((flags & 1) != 0) c *= 1.0 - P2.z * occlusion(uv, texel);
    if ((flags & 8) != 0) c += texture(uBloom, uv).rgb * P3.y;
    if ((flags & 4) != 0) c = graded(c);
    if ((flags & 16) != 0) c *= 0.5;
    if ((flags & 32) != 0) {   // dev: the view distance / 65536 in 24 bits (red the high byte, blue the low), background black
        float d = depthAt(uv);
        float v = d >= 0.99999 ? 0.0 : clamp(viewDistance(d) / 65536.0, 0.0, 1.0) * 16777215.0;
        c = vec3(floor(v / 65536.0), mod(floor(v / 256.0), 256.0), mod(v, 256.0)) / 255.0;
    }
    fragColor = vec4(c, scene.a);
}
