#include "ff_vfx.hpp"

extern "C" {
#include "ff_json.h"
#include "ff_png.h"
}

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>

namespace ff_vfx {

constexpr float PI = 3.14159265358979323846f;
constexpr float TAU = 6.28318530717958647692f;

struct Vec2 {
    float x = 0.0f, y = 0.0f;
    constexpr Vec2() = default;
    constexpr Vec2(float x_, float y_) : x(x_), y(y_) {}
    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    Vec2 operator/(float s) const { return {x / s, y / s}; }
};

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    constexpr Vec3() = default;
    constexpr Vec3(float v) : x(v), y(v), z(v) {}
    constexpr Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator*(const Vec3& o) const { return {x * o.x, y * o.y, z * o.z}; }
};

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
inline Vec3 mix3(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }
inline float dot2(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
inline float len2(Vec2 v) { return std::sqrt(v.x * v.x + v.y * v.y); }

inline float smoothstep(float e0, float e1, float x) {
    if (std::fabs(e1 - e0) < 1e-6f) return x >= e1 ? 1.0f : 0.0f;
    float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline Vec2 rot2(Vec2 p, float rad) {
    float c = std::cos(rad), s = std::sin(rad);
    return {p.x * c - p.y * s, p.x * s + p.y * c};
}

inline float wrap_angle(float a) {
    while (a > PI) a -= TAU;
    while (a < -PI) a += TAU;
    return a;
}

inline float sd_segment(Vec2 p, Vec2 a, Vec2 b) {
    Vec2 pa = p - a, ba = b - a;
    float denom = dot2(ba, ba);
    float h = denom > 1e-8f ? clampf(dot2(pa, ba) / denom, 0.0f, 1.0f) : 0.0f;
    return len2(pa - ba * h);
}

inline float hash21(float x, float y, uint32_t seed) {
    uint32_t ix = static_cast<uint32_t>(static_cast<int32_t>(std::floor(x)));
    uint32_t iy = static_cast<uint32_t>(static_cast<int32_t>(std::floor(y)));
    uint32_t h = ix * 374761393u + iy * 668265263u + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0x00FFFFFFu) / 16777216.0f;
}

inline float hash11(uint32_t n, uint32_t seed) {
    uint32_t h = n * 747796405u + seed * 2891336453u + 1013904223u;
    h = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
    h = (h >> 22u) ^ h;
    return static_cast<float>(h & 0x00FFFFFFu) / 16777216.0f;
}

inline float value_noise2(float x, float y, uint32_t seed) {
    float fx = std::floor(x), fy = std::floor(y);
    float tx = x - fx, ty = y - fy;
    float ux = tx * tx * (3.0f - 2.0f * tx);
    float uy = ty * ty * (3.0f - 2.0f * ty);
    float a = hash21(fx, fy, seed);
    float b = hash21(fx + 1.0f, fy, seed);
    float c = hash21(fx, fy + 1.0f, seed);
    float d = hash21(fx + 1.0f, fy + 1.0f, seed);
    return mixf(mixf(a, b, ux), mixf(c, d, ux), uy);
}

inline float fbm2(float x, float y, uint32_t seed, int octaves = 4) {
    float sum = 0.0f, amp = 0.5f, freq = 1.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * value_noise2(x * freq, y * freq, seed + static_cast<uint32_t>(i) * 97u);
        freq *= 2.03f;
        amp *= 0.5f;
    }
    return sum;
}

// Seamless periodic noise in time t in [0, 1] by blending two phase-shifted slices
inline float fbm_loop(Vec2 p, float t, float speed, uint32_t seed, int octaves = 4) {
    float ang = t * TAU;
    float ox = std::cos(ang) * speed * 0.45f;
    float oy = std::sin(ang) * speed * 0.45f;
    return fbm2(p.x + ox, p.y + oy, seed, octaves);
}

bool parse_hex_rgb(const char* s, Vec3& out) {
    if (!s || !*s) return false;
    if (*s == '#') ++s;
    if (std::strlen(s) != 6) return false;
    unsigned int r = 0, g = 0, b = 0;
    if (std::sscanf(s, "%02x%02x%02x", &r, &g, &b) != 3) return false;
    out = {static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f, static_cast<float>(b) / 255.0f};
    return true;
}

Vec3 derive_core_color(const Vec3& c) {
    return mix3(c, Vec3(1.0f, 0.99f, 0.95f), 0.78f);
}

Vec3 derive_edge_color(const Vec3& c) {
    return {c.x * 0.42f, c.y * 0.28f, c.z * 0.52f};
}

enum class LayerType {
    ArcSlash,
    Ring,
    Rune,
    Vortex,
    Bolt,
    Beam,
    Flame,
    Sparks,
    Glow
};

struct VfxLayer {
    LayerType type = LayerType::Glow;
    bool additive = true;
    float t_start = 0.0f;
    float t_end = 1.0f;
    float fade_in = 0.12f;
    float fade_out = 0.25f;

    Vec2 offset{0.0f, 0.0f};
    float scale = 1.0f;
    float tilt = 1.0f; // Y squash for 2.5D ground perspective (e.g. 0.55)
    float angle_deg = 0.0f;

    // Shape / animation parameters
    float r0 = 0.15f;
    float r1 = 0.78f;
    float width = 0.16f;
    float arc_start_deg = -135.0f;
    float arc_end_deg = 105.0f;
    float arc_span_deg = 125.0f;
    float spin = 1.0f;
    float erosion = 0.35f;
    float noise_scale = 5.0f;
    float noise_speed = 2.0f;
    float intensity = 1.25f;
    float speed = 0.85f;
    float gravity = 0.0f;
    int count = 14;
    int sides = 6;
    uint32_t seed = 1337u;

    Vec3 core_color{1.0f, 0.98f, 0.92f};
    Vec3 color{0.35f, 0.88f, 1.0f};
    Vec3 edge_color{0.12f, 0.22f, 0.55f};
};

struct GrayMask {
    int w = 0, h = 0;
    std::vector<float> data;

    bool valid() const { return w > 0 && h > 0 && !data.empty(); }

    bool load_file(const char* path) {
        if (!path || !*path) return false;
        size_t len = std::strlen(path);
        if (len >= 4 && std::strcmp(path + len - 4, ".pgm") == 0) {
            FILE* f = std::fopen(path, "rb");
            if (!f) return false;
            char magic[8] = {};
            if (std::fscanf(f, "%7s", magic) != 1 || std::strcmp(magic, "P5") != 0) {
                std::fclose(f);
                return false;
            }
            int c = std::fgetc(f);
            while (c == ' ' || c == '\n' || c == '\r' || c == '\t') c = std::fgetc(f);
            while (c == '#') {
                while (c != '\n' && c != EOF) c = std::fgetc(f);
                c = std::fgetc(f);
            }
            std::ungetc(c, f);
            int maxv = 255;
            if (std::fscanf(f, "%d %d %d", &w, &h, &maxv) != 3 || w <= 0 || h <= 0) {
                std::fclose(f);
                return false;
            }
            std::fgetc(f);
            std::vector<uint8_t> raw(static_cast<size_t>(w) * h);
            size_t rd = std::fread(raw.data(), 1, raw.size(), f);
            std::fclose(f);
            if (rd != raw.size()) return false;
            data.resize(raw.size());
            float inv = 1.0f / std::max(1, maxv);
            for (size_t i = 0; i < raw.size(); ++i) data[i] = static_cast<float>(raw[i]) * inv;
            return true;
        }
        int pw = 0, ph = 0;
        uint8_t* rgba = ff_read_png_rgba(path, &pw, &ph);
        if (!rgba || pw <= 0 || ph <= 0) {
            if (rgba) std::free(rgba);
            return false;
        }
        w = pw;
        h = ph;
        data.resize(static_cast<size_t>(w) * h);
        for (size_t i = 0; i < data.size(); ++i) {
            float lum = (0.299f * rgba[i * 4 + 0] + 0.587f * rgba[i * 4 + 1] + 0.114f * rgba[i * 4 + 2]) / 255.0f;
            float a = static_cast<float>(rgba[i * 4 + 3]) / 255.0f;
            data[i] = lum * a;
        }
        std::free(rgba);
        return true;
    }

    float sample(float u, float v) const {
        if (!valid() || u < 0.0f || u > 1.0f || v < 0.0f || v > 1.0f) return 0.0f;
        float fx = u * (w - 1);
        float fy = v * (h - 1);
        int x0 = static_cast<int>(fx), y0 = static_cast<int>(fy);
        int x1 = std::min(x0 + 1, w - 1);
        int y1 = std::min(y0 + 1, h - 1);
        float tx = fx - x0, ty = fy - y0;
        float a = data[static_cast<size_t>(y0) * w + x0];
        float b = data[static_cast<size_t>(y0) * w + x1];
        float c = data[static_cast<size_t>(y1) * w + x0];
        float d = data[static_cast<size_t>(y1) * w + x1];
        return mixf(mixf(a, b, tx), mixf(c, d, tx), ty);
    }
};

struct VfxBlueprint {
    std::string id = "fx_custom";
    std::string kind = "";
    std::string display_zh = "自定义特效";
    std::string mask_path = "";
    int cell = 64;
    int frames = 12;
    int cols = 0;
    int rows = 0;
    int fps = 16;
    bool loop = false;
    int style = FF_VFX_STYLE_SMOOTH;
    bool outline = false;
    int blend = FF_VFX_BLEND_ADD;
    Vec2 pivot{0.5f, 0.5f};
    int contact_frame = -1;
    bool contact_authored = false;
    float contact_phase = -1.0f;
    int contact_beat = -1;
    uint32_t seed = 1337u;
    float angle_deg = 0.0f;
    GrayMask mask;
    std::vector<VfxLayer> layers;
};

LayerType parse_layer_type(const char* s) {
    if (!s) return LayerType::Glow;
    if (!std::strcmp(s, "arc_slash") || !std::strcmp(s, "slash")) return LayerType::ArcSlash;
    if (!std::strcmp(s, "ring") || !std::strcmp(s, "shockwave")) return LayerType::Ring;
    if (!std::strcmp(s, "rune") || !std::strcmp(s, "rune_ring") || !std::strcmp(s, "magic_circle")) return LayerType::Rune;
    if (!std::strcmp(s, "vortex") || !std::strcmp(s, "spiral")) return LayerType::Vortex;
    if (!std::strcmp(s, "bolt") || !std::strcmp(s, "lightning")) return LayerType::Bolt;
    if (!std::strcmp(s, "beam") || !std::strcmp(s, "pillar")) return LayerType::Beam;
    if (!std::strcmp(s, "flame") || !std::strcmp(s, "burn") || !std::strcmp(s, "smoke") || !std::strcmp(s, "poison")) return LayerType::Flame;
    if (!std::strcmp(s, "sparks") || !std::strcmp(s, "particles") || !std::strcmp(s, "burst")) return LayerType::Sparks;
    return LayerType::Glow;
}

int parse_style_str(const char* s, int def) {
    if (!s) return def;
    if (!std::strcmp(s, "pixel")) return FF_VFX_STYLE_PIXEL;
    if (!std::strcmp(s, "cel")) return FF_VFX_STYLE_CEL;
    if (!std::strcmp(s, "sakuga")) return FF_VFX_STYLE_SAKUGA;
    if (!std::strcmp(s, "smooth")) return FF_VFX_STYLE_SMOOTH;
    return def;
}

int parse_blend_str(const char* s, int def) {
    if (!s) return def;
    if (!std::strcmp(s, "alpha")) return FF_VFX_BLEND_ALPHA;
    if (!std::strcmp(s, "add") || !std::strcmp(s, "additive")) return FF_VFX_BLEND_ADD;
    return def;
}

// Evaluates scalar energy density e in [0, ~2.0] for one layer at normalized pixel coords p in [-1, 1]
float eval_layer_energy(const VfxLayer& L, Vec2 p_world, float global_t, bool loop) {
    if (global_t < L.t_start || global_t > L.t_end) return 0.0f;
    float dur = std::max(1e-4f, L.t_end - L.t_start);
    float u = clampf((global_t - L.t_start) / dur, 0.0f, 1.0f);

    float env = 1.0f;
    if (!loop) {
        if (L.fade_in > 1e-4f) env *= smoothstep(0.0f, L.fade_in, u);
        if (L.fade_out > 1e-4f) env *= 1.0f - smoothstep(1.0f - L.fade_out, 1.0f, u);
    }
    if (env <= 1e-4f) return 0.0f;

    Vec2 p = (p_world - L.offset) / std::max(0.05f, L.scale);
    if (std::fabs(L.angle_deg) > 1e-3f) {
        p = rot2(p, -L.angle_deg * PI / 180.0f);
    }
    if (L.tilt > 0.05f && std::fabs(L.tilt - 1.0f) > 1e-3f) {
        p.y /= L.tilt;
    }

    float r = len2(p);
    float ang = std::atan2(p.y, p.x);
    float e = 0.0f;

    switch (L.type) {
        case LayerType::ArcSlash: {
            // Fast ease-out sweep of a tapered crescent blade
            float ease = 1.0f - std::pow(1.0f - u, 2.6f);
            float head = (L.arc_start_deg + (L.arc_end_deg - L.arc_start_deg) * ease) * PI / 180.0f;
            float span = (L.arc_span_deg * PI / 180.0f) * (1.0f - 0.35f * u);
            float dir = (L.arc_end_deg >= L.arc_start_deg) ? 1.0f : -1.0f;
            float rel = wrap_angle((head - ang) * dir);
            if (rel < -0.12f || rel > span) return 0.0f;
            float along = clampf(rel / std::max(0.05f, span), 0.0f, 1.0f); // 0 = blade tip, 1 = tail

            float radius = mixf(L.r0, L.r1, 0.72f + 0.28f * ease);
            float taper = std::sin(clampf(along, 0.0f, 1.0f) * PI);
            taper = std::pow(taper, 0.55f) * (1.0f - 0.45f * along);
            float half_w = std::max(0.015f, L.width * (0.25f + 0.95f * taper));

            // Crescent asymmetry: outer edge sharp, inner edge wispy
            float dr = r - radius;
            float w_side = (dr > 0.0f) ? (half_w * 0.55f) : (half_w * 1.35f);
            float radial = 1.0f - smoothstep(0.0f, w_side, std::fabs(dr));

            float tip_mask = smoothstep(-0.04f, 0.08f, along) * (1.0f - smoothstep(0.62f, 1.0f, along));
            float base = radial * tip_mask;
            if (base <= 1e-4f) return 0.0f;
            float n = fbm2(ang * L.noise_scale * 0.6f + u * L.noise_speed * 2.5f, r * L.noise_scale, L.seed, 3);
            float erode_thresh = L.erosion * (0.28f + 0.78f * u + 0.42f * along);
            float mask = base * smoothstep(erode_thresh - 0.25f, erode_thresh + 0.28f, base + (n - 0.42f) * 0.55f);

            // White-hot leading ridge
            float core = std::exp(-std::pow(dr / std::max(0.012f, half_w * 0.24f), 2.0f)) *
                         smoothstep(0.0f, 0.10f, along) * (1.0f - smoothstep(0.30f, 0.78f, along));
            e = (mask * 0.95f + core * 0.95f) * env;
            break;
        }
        case LayerType::Ring: {
            float ease = 1.0f - std::pow(1.0f - u, 2.2f);
            float rad = mixf(L.r0, L.r1, ease);
            float w = std::max(0.015f, L.width * (1.15f - 0.55f * u));
            float n = loop
                ? fbm_loop(p * L.noise_scale, u, L.noise_speed, L.seed, 3)
                : fbm2(p.x * L.noise_scale + u * L.noise_speed, p.y * L.noise_scale - u * L.noise_speed, L.seed, 3);
            float dr = std::fabs(r - rad + (n - 0.5f) * w * 0.75f);
            float band = std::exp(-std::pow(dr / (w * 0.52f), 2.0f));
            float erode = band * smoothstep(L.erosion * u, L.erosion * u + 0.38f, band + (n - 0.42f) * 0.48f);
            e = (band * 0.55f + erode * 0.95f) * env;
            break;
        }
        case LayerType::Rune: {
            float rot = (loop ? (u * TAU * std::round(std::max(1.0f, std::fabs(L.spin)))) : (u * TAU * L.spin));
            if (L.spin < 0.0f) rot = -rot;
            Vec2 pr = rot2(p, rot);
            float rr = len2(pr);
            float ar = std::atan2(pr.y, pr.x);

            float outer_r = L.r1;
            float inner_r = L.r0 > 0.05f ? L.r0 : (L.r1 * 0.68f);
            float w = std::max(0.014f, L.width * 0.32f);

            // Outer & inner concentric rings
            float ring1 = std::exp(-std::pow((rr - outer_r) / w, 2.0f));
            float ring2 = std::exp(-std::pow((rr - inner_r) / (w * 0.9f), 2.0f));

            // Inscribed regular N-gon (e.g., hexagram / star)
            int n_sides = std::max(3, std::min(12, L.sides));
            float sec = TAU / static_cast<float>(n_sides);
            float poly = 0.0f;
            if (L.sides == 5) {
                // Crisp 5-point pentagram star inscribed in inner_r..outer_r
                float star_d = 10.0f;
                float r_star = outer_r * 0.96f;
                for (int k = 0; k < 5; ++k) {
                    float a0 = rot + TAU * static_cast<float>((k * 2) % 5) / 5.0f - PI * 0.5f;
                    float a1 = rot + TAU * static_cast<float>(((k + 1) * 2) % 5) / 5.0f - PI * 0.5f;
                    Vec2 v0{std::cos(a0) * r_star, std::sin(a0) * r_star};
                    Vec2 v1{std::cos(a1) * r_star, std::sin(a1) * r_star};
                    star_d = std::min(star_d, sd_segment(p, v0, v1));
                }
                float star_line = std::exp(-std::pow(star_d / (w * 0.65f), 2.0f));
                float mid_ring = std::exp(-std::pow((rr - r_star * 0.382f) / (w * 0.72f), 2.0f));
                poly = std::max(star_line, mid_ring * 0.78f);
            } else {
                auto poly_edge = [&](float a_in) {
                    float a_mod = std::fmod(a_in + PI + TAU, sec) - sec * 0.5f;
                    float d_poly = rr * std::cos(a_mod) - inner_r * std::cos(sec * 0.5f);
                    return std::exp(-std::pow(d_poly / (w * 0.85f), 2.0f)) * smoothstep(outer_r + 0.05f, outer_r - 0.02f, rr);
                };
                poly = std::max(poly_edge(ar), poly_edge(ar + sec * 0.5f));
            }

            // Tick glyphs between inner & outer ring
            float tick_ang = std::fmod(ar + PI + TAU, TAU / 12.0f) - (TAU / 24.0f);
            float tick = smoothstep(0.09f, 0.02f, std::fabs(tick_ang)) *
                         smoothstep(inner_r, inner_r + 0.04f, rr) *
                         (1.0f - smoothstep(outer_r - 0.04f, outer_r, rr));

            // Orbiting energy nodes
            float nodes = 0.0f;
            int n_nodes = std::max(3, std::min(8, L.count));
            for (int k = 0; k < n_nodes; ++k) {
                float ka = -rot * 1.5f + TAU * static_cast<float>(k) / static_cast<float>(n_nodes);
                Vec2 np{std::cos(ka) * outer_r, std::sin(ka) * outer_r};
                float d = len2(p - np);
                nodes = std::max(nodes, std::exp(-std::pow(d / (w * 2.2f), 2.0f)));
            }

            float pulse = 0.84f + 0.16f * std::sin(u * TAU * 2.0f);
            float soft_fill = std::exp(-std::pow(rr / (outer_r * 0.88f), 2.0f)) * (L.sides == 5 ? 0.18f : 0.28f);
            e = (std::max({ring1, ring2 * 0.9f, poly * (L.sides == 5 ? 1.15f : 0.85f), tick * 0.65f, nodes * 1.25f}) + soft_fill) * pulse * env;
            break;
        }
        case LayerType::Vortex: {
            if (r > 0.98f) return 0.0f;
            float arms = static_cast<float>(std::max(2, std::min(8, L.sides)));
            float spin_t = loop ? (u * TAU * std::round(std::max(1.0f, std::fabs(L.spin)))) : (u * TAU * L.spin);
            float swirl = ang * arms + r * 7.5f - spin_t * 2.0f;
            float spiral = 0.5f + 0.5f * std::sin(swirl);
            spiral = std::pow(spiral, 1.8f);

            float n = loop
                ? fbm_loop(Vec2(p.x * L.noise_scale, p.y * L.noise_scale), u, L.noise_speed, L.seed, 3)
                : fbm2(p.x * L.noise_scale + u * 2.0f, p.y * L.noise_scale - u * 2.0f, L.seed, 3);
            float rad_env = smoothstep(L.r1, L.r0 * 0.5f, r) * smoothstep(0.02f, 0.14f, r);
            float core = std::exp(-std::pow(r / std::max(0.08f, L.r0 + 0.12f), 2.0f)) * 0.95f;
            e = (spiral * rad_env * (0.65f + 0.7f * n) + core) * env;
            break;
        }
        case LayerType::Bolt: {
            // Multi-segment jagged lightning bolt from top to bottom (or rotated via angle_deg)
            int segs = std::max(5, std::min(16, L.count));
            uint32_t frame_seed = L.seed + static_cast<uint32_t>(std::floor(u * 12.0f)) * 7919u;
            float y_top = -L.r1;
            float y_bot = L.r1;
            float min_d = 10.0f;
            float fork_d = 10.0f;

            Vec2 prev{0.0f, y_top};
            for (int s = 1; s <= segs; ++s) {
                float frac = static_cast<float>(s) / static_cast<float>(segs);
                float jitter = (s == segs) ? 0.0f : (hash11(static_cast<uint32_t>(s), frame_seed) - 0.5f) * 2.0f * L.width * 1.9f;
                Vec2 cur{jitter, mixf(y_top, y_bot, frac)};
                min_d = std::min(min_d, sd_segment(p, prev, cur));

                // Side fork on middle segments
                if (s > 1 && s < segs - 1 && hash11(static_cast<uint32_t>(s + 100), frame_seed) > 0.52f) {
                    float fdir = (hash11(static_cast<uint32_t>(s + 200), frame_seed) > 0.5f) ? 1.0f : -1.0f;
                    Vec2 tip{cur.x + fdir * (0.22f + 0.2f * hash11(static_cast<uint32_t>(s + 300), frame_seed)),
                             cur.y + 0.22f};
                    fork_d = std::min(fork_d, sd_segment(p, cur, tip));
                }
                prev = cur;
            }

            float w = std::max(0.015f, L.width * 0.26f);
            float core = std::exp(-std::pow(min_d / w, 2.0f)) * 1.35f;
            float halo = std::exp(-min_d / (w * 2.8f)) * 0.48f;
            float fork = std::exp(-std::pow(fork_d / (w * 0.72f), 2.0f)) * 0.85f;
            float y_soft = smoothstep(0.95f, 0.76f, std::fabs(p.y));
            float flicker = 0.75f + 0.25f * hash11(999u, frame_seed);
            e = (core + halo + fork) * y_soft * flicker * env;
            break;
        }
        case LayerType::Beam: {
            // Vertical energy pillar with pulsing width and FBM plasma walls
            float pulse = 0.75f + 0.35f * std::sin(u * PI);
            float half_w = std::max(0.02f, L.width * pulse);
            float n = fbm2(p.x * L.noise_scale, p.y * L.noise_scale * 0.6f + u * L.noise_speed * 4.0f, L.seed, 3);
            float x_dist = std::fabs(p.x + (n - 0.5f) * half_w * 0.45f);
            float y_mask = smoothstep(std::min(0.92f, L.r1), std::min(0.92f, L.r1) * 0.68f, std::fabs(p.y));
            float core = std::exp(-std::pow(x_dist / (half_w * 0.38f), 2.0f)) * 1.25f;
            float aura = std::exp(-std::pow(x_dist / (half_w * 1.25f), 2.0f)) * (0.50f + 0.50f * n);
            e = (core + aura) * y_mask * env;
            break;
        }
        case LayerType::Flame: {
            // Rising advected flame/poison plume centered slightly low
            Vec2 q = p;
            q.y += 0.12f;
            float ny = clampf((0.65f - q.y) / 1.35f, 0.0f, 1.0f); // 0 at bottom, 1 at top tip
            float max_w = L.width * 2.1f * std::sin(std::pow(ny, 0.62f) * PI) * (1.15f - 0.55f * ny);
            float scroll = loop ? std::sin(u * TAU) * 0.6f : (u * L.noise_speed * 2.4f);
            float n = loop
                ? fbm_loop(Vec2(q.x * L.noise_scale, q.y * L.noise_scale * 0.85f), u, L.noise_speed * 1.6f, L.seed, 4)
                : fbm2(q.x * L.noise_scale, q.y * L.noise_scale * 0.85f + scroll, L.seed, 4);
            float sway = (n - 0.5f) * 0.35f * ny;
            float dx = std::fabs(q.x + sway);
            float shape = 1.0f - smoothstep(max_w * 0.15f, std::max(0.03f, max_w), dx);
            float y_env = smoothstep(0.0f, 0.18f, ny) * (1.0f - smoothstep(0.68f, 1.0f, ny));
            float density = shape * y_env + (n - 0.45f) * 0.65f * y_env;
            float thresh = L.erosion * (0.35f + 0.65f * ny);
            e = smoothstep(thresh, thresh + 0.48f, density) * (1.25f - 0.35f * ny) * env;
            break;
        }
        case LayerType::Sparks: {
            int n_pts = std::max(1, std::min(48, L.count));
            float acc = 0.0f;
            for (int k = 0; k < n_pts; ++k) {
                uint32_t ks = L.seed + static_cast<uint32_t>(k) * 313u;
                float a0 = hash11(1u, ks) * TAU;
                float spd = L.speed * (0.45f + 0.75f * hash11(2u, ks));
                float t_off = loop ? hash11(3u, ks) : (hash11(3u, ks) * 0.22f);
                float pt = loop ? std::fmod(u + t_off, 1.0f) : clampf((u - t_off) / std::max(0.15f, 1.0f - t_off), 0.0f, 1.0f);
                if (!loop && u < t_off) continue;

                float ease_t = 1.0f - std::pow(1.0f - pt, 1.8f);
                float dist = mixf(L.r0, L.r1 * spd, ease_t);
                Vec2 vel{std::cos(a0) * spd, std::sin(a0) * spd};
                Vec2 pos{vel.x * dist / std::max(0.1f, spd), vel.y * dist / std::max(0.1f, spd) + 0.5f * L.gravity * pt * pt};
                Vec2 tail = pos - vel * (L.width * 0.65f * (1.0f - 0.6f * pt));

                float d = sd_segment(p, tail, pos);
                float rad = std::max(0.012f, L.width * 0.16f * (1.1f - 0.65f * pt));
                float fade = smoothstep(0.0f, 0.12f, pt) * (1.0f - smoothstep(0.55f, 1.0f, pt));
                acc += std::exp(-std::pow(d / rad, 2.0f)) * fade;
            }
            e = acc * env;
            break;
        }
        case LayerType::Glow: {
            float rad = mixf(L.r0, L.r1, u);
            float pulse = loop ? (0.8f + 0.2f * std::sin(u * TAU)) : (1.0f - 0.35f * u);
            float g = std::exp(-std::pow(r / std::max(0.05f, rad), 2.0f));
            e = g * pulse * env;
            break;
        }
    }

    // Soft cell-border safety fade so glows never hard-clip on sprite edges
    float edge_fade = smoothstep(0.99f, 0.88f, std::max(std::fabs(p_world.x), std::fabs(p_world.y)));
    return std::max(0.0f, e * L.intensity * edge_fade);
}

Vec3 color_ramp(const VfxLayer& L, float e) {
    float t = clampf(e, 0.0f, 1.8f);
    if (t < 0.42f) {
        return mix3(L.edge_color, L.color, t / 0.42f);
    } else if (t < 0.88f) {
        return mix3(L.color, mix3(L.color, L.core_color, 0.22f), (t - 0.42f) / 0.46f);
    } else {
        return mix3(mix3(L.color, L.core_color, 0.22f), L.core_color, clampf((t - 0.88f) / 0.72f, 0.0f, 1.0f));
    }
}

void composite_pixel(const VfxBlueprint& bp, Vec2 p, float t, float& out_r, float& out_g, float& out_b, float& out_a) {
    float ar = 0.0f, ag = 0.0f, ab = 0.0f, aa = 0.0f;
    for (const auto& L : bp.layers) {
        float e = eval_layer_energy(L, p, t, bp.loop);
        if (e <= 1e-4f) continue;

        if (bp.style == FF_VFX_STYLE_CEL) {
            // Crisp anime VFX quantization into 3 clean tiers
            if (e < 0.18f) continue;
            else if (e < 0.55f) e = 0.42f;
            else if (e < 1.05f) e = 0.88f;
            else e = 1.45f;
        }

        Vec3 col = color_ramp(L, e);
        float a = clampf(e, 0.0f, 1.0f);
        if (bp.style == FF_VFX_STYLE_CEL) a = (e > 0.18f) ? 0.96f : 0.0f;

        if (L.additive) {
            ar += col.x * e;
            ag += col.y * e;
            ab += col.z * e;
            aa = clampf(aa + a * (1.0f - aa * 0.55f), 0.0f, 1.0f);
        } else {
            ar = col.x * a + ar * (1.0f - a);
            ag = col.y * a + ag * (1.0f - a);
            ab = col.z * a + ab * (1.0f - a);
            aa = a + aa * (1.0f - a);
        }
    }

    // Soft shoulder tone-map so additive overlaps stay vivid instead of clipping flat
    auto tonemap = [](float x) { return x / (1.0f + 0.35f * x) * 1.18f; };
    out_r = clampf(tonemap(ar), 0.0f, 1.0f);
    out_g = clampf(tonemap(ag), 0.0f, 1.0f);
    out_b = clampf(tonemap(ab), 0.0f, 1.0f);
    out_a = clampf(aa, 0.0f, 1.0f);
}

void apply_optional_outline(uint8_t* cell_rgba, int cell) {
    std::vector<uint8_t> copy(cell_rgba, cell_rgba + static_cast<size_t>(cell) * cell * 4);
    for (int y = 0; y < cell; ++y) {
        for (int x = 0; x < cell; ++x) {
            size_t idx = (static_cast<size_t>(y) * cell + x) * 4;
            if (copy[idx + 3] > 28) continue;
            bool near = false;
            const int dx[4] = {-1, 1, 0, 0};
            const int dy[4] = {0, 0, -1, 1};
            for (int k = 0; k < 4; ++k) {
                int nx = x + dx[k], ny = y + dy[k];
                if (nx >= 0 && nx < cell && ny >= 0 && ny < cell) {
                    if (copy[(static_cast<size_t>(ny) * cell + nx) * 4 + 3] > 96) {
                        near = true;
                        break;
                    }
                }
            }
            if (near) {
                cell_rgba[idx + 0] = 18;
                cell_rgba[idx + 1] = 14;
                cell_rgba[idx + 2] = 28;
                cell_rgba[idx + 3] = 230;
            }
        }
    }
}

struct RGBAf {
    float r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;
};

inline void blend_over_f(RGBAf& dst, float r, float g, float b, float a) {
    a = clampf(a, 0.0f, 1.0f);
    float oa = a + dst.a * (1.0f - a);
    if (oa > 1e-5f) {
        dst.r = (r * a + dst.r * dst.a * (1.0f - a)) / oa;
        dst.g = (g * a + dst.g * dst.a * (1.0f - a)) / oa;
        dst.b = (b * a + dst.b * dst.a * (1.0f - a)) / oa;
    }
    dst.a = oa;
}

inline float sd_star4(Vec2 p, Vec2 c, float rx, float ry, float sharp, float angle = 0.0f) {
    Vec2 d = p - c;
    float ca = std::cos(angle), sa = std::sin(angle);
    float lx = std::fabs(d.x * ca + d.y * sa) / (rx + 1e-6f);
    float ly = std::fabs(-d.x * sa + d.y * ca) / (ry + 1e-6f);
    return (std::pow(lx, sharp) + std::pow(ly, sharp) - 1.0f) * std::min(rx, ry);
}

inline void sakuga_palette(const VfxBlueprint& bp, Vec3& out_main, Vec3& out_core, Vec3& out_edge) {
    if (!bp.layers.empty()) {
        out_main = bp.layers[0].color;
        out_core = bp.layers[0].core_color;
        out_edge = bp.layers[0].edge_color;
    } else {
        out_main = {0.98f, 0.16f, 0.36f};
        out_core = {1.0f, 0.96f, 0.72f};
        out_edge = {0.26f, 0.05f, 0.18f};
    }
}

enum class SakugaArchetype { Slash, Bolt, HitSpark, Burst };

inline SakugaArchetype resolve_sakuga_archetype(const VfxBlueprint& bp) {
    if (bp.kind == "slash") return SakugaArchetype::Slash;
    if (bp.kind == "bolt" || bp.kind == "beam") return SakugaArchetype::Bolt;
    if (bp.kind == "hit_spark") return SakugaArchetype::HitSpark;
    if (!bp.layers.empty()) {
        switch (bp.layers[0].type) {
            case LayerType::ArcSlash: return SakugaArchetype::Slash;
            case LayerType::Bolt:
            case LayerType::Beam:     return SakugaArchetype::Bolt;
            case LayerType::Sparks:   return SakugaArchetype::HitSpark;
            default:                  return SakugaArchetype::Burst;
        }
    }
    return SakugaArchetype::Burst;
}

// The same 14-beat mapping is used for normal frames and the authored contact pose.
int sakuga_beat(int fi, int frames) {
    int count = std::max(4, frames);
    int beat = (count == 14) ? fi : static_cast<int>(std::round(static_cast<float>(fi) / static_cast<float>(count - 1) * 13.0f));
    return std::max(0, std::min(13, beat));
}

RGBAf eval_sakuga_pixel(const VfxBlueprint& bp, Vec2 p_in, int beat) {
    Vec2 p = p_in;
    if (std::fabs(bp.angle_deg) > 1e-3f) {
        p = rot2(p, -bp.angle_deg * PI / 180.0f);
    }

    // Micro-shake hit-stop on peak frames
    if (beat == 3) { p.x += 0.03f; p.y -= 0.02f; }
    if (beat == 4) { p.x -= 0.025f; p.y += 0.015f; }

    Vec3 c_main, c_core, c_edge;
    sakuga_palette(bp, c_main, c_core, c_edge);
    Vec3 c_gold{1.0f, 0.88f, 0.24f};

    RGBAf out{};
    SakugaArchetype arch = resolve_sakuga_archetype(bp);

    // Optional Mode 2: Grayscale Brushstroke Mask Driven Sakuga
    if (bp.mask.valid()) {
        if (arch == SakugaArchetype::Slash) {
            Vec2 c{-0.10f, 0.06f};
            Vec2 d = p - c;
            float r = len2(d);
            float ang = std::atan2(d.y, d.x);
            float arc_u = (ang + 2.35f) / 3.90f;

            if (beat <= 1) {
                float t = (beat == 0) ? 0.0f : 1.0f;
                float ds = sd_star4(p, {-0.52f, -0.46f}, mixf(0.18f, 0.36f, t), mixf(0.12f, 0.24f, t), 0.45f, -0.6f);
                if (ds < 0.0f) blend_over_f(out, 1.0f, 1.0f, 1.0f, 1.0f);
                else if (ds < 0.035f) blend_over_f(out, c_main.x, c_main.y, c_main.z, 1.0f);
                return out;
            }
            if (beat == 2) {
                out = {0.05f, 0.02f, 0.05f, 1.0f};
                float val = bp.mask.sample(arc_u, (r / 1.12f - 0.14f) / 0.86f);
                float d_needle = sd_segment(p, {-0.88f, -0.50f}, {0.88f, 0.42f}) - 0.025f;
                if (val > 0.24f || d_needle < 0.0f) out = {1.0f, 1.0f, 1.0f, 1.0f};
                return out;
            }
            float prog = clampf(static_cast<float>(beat - 3) / 10.0f, 0.0f, 1.0f);
            float tail_mask = smoothstep(prog * 0.72f - 0.10f, prog * 0.72f + 0.18f, arc_u);
            float val = bp.mask.sample(arc_u - prog * 0.22f, (r - (0.14f + prog * 0.08f)) / (0.86f + prog * 0.10f)) * tail_mask;
            float thresh = mixf(0.14f, 0.78f, smoothstep(0.05f, 0.95f, prog));
            if (val > thresh) {
                float norm = clampf((val - thresh) / (1.0f - thresh + 1e-4f), 0.0f, 1.0f);
                if (norm > 0.72f && beat <= 6) blend_over_f(out, 1.0f, 1.0f, 1.0f, 1.0f);
                else if (norm > 0.42f && beat <= 8) blend_over_f(out, c_gold.x, c_gold.y, c_gold.z, 1.0f);
                else if (norm > 0.16f) blend_over_f(out, c_main.x, c_main.y, c_main.z, 1.0f);
                else blend_over_f(out, c_edge.x, c_edge.y, c_edge.z, 0.95f);
            }
            if (beat <= 5) {
                float sp = static_cast<float>(beat - 3) / 2.0f;
                float ds = sd_star4(p, {0.42f, 0.18f}, mixf(0.42f, 0.14f, sp), mixf(0.20f, 0.08f, sp), 0.46f, 0.35f);
                if (ds < 0.0f) blend_over_f(out, ds < -0.03f ? 1.0f : c_gold.x, ds < -0.03f ? 1.0f : c_gold.y, ds < -0.03f ? 1.0f : c_gold.z, 1.0f);
            }
            return out;
        } else {
            float r = len2(p);
            if (beat <= 1) {
                float t = (beat == 0) ? 0.0f : 1.0f;
                float rad = mixf(0.24f, 0.15f, t);
                if (r < rad) blend_over_f(out, c_main.x, c_main.y, c_main.z, 1.0f);
                if (r < rad * 0.72f) blend_over_f(out, c_gold.x, c_gold.y, c_gold.z, 1.0f);
                if (r < rad * 0.42f) blend_over_f(out, 1.0f, 1.0f, 1.0f, 1.0f);
                return out;
            }
            if (beat == 2) {
                out = {0.06f, 0.02f, 0.02f, 1.0f};
                float val = bp.mask.sample((p.x / 1.12f) * 0.5f + 0.5f, (p.y / 1.12f) * 0.5f + 0.5f);
                if (val > 0.26f) out = {1.0f, 1.0f, 1.0f, 1.0f};
                return out;
            }
            float prog = clampf(static_cast<float>(beat - 3) / 10.0f, 0.0f, 1.0f);
            float scale = mixf(0.85f, 1.28f, smoothstep(0.0f, 0.9f, prog));
            Vec2 rp = rot2(p, prog * 0.22f) / scale;
            float val = bp.mask.sample(rp.x * 0.5f + 0.5f, rp.y * 0.5f + 0.5f);
            float hole_r = (beat >= 5) ? mixf(0.06f, 0.58f, smoothstep(0.15f, 0.95f, prog)) : 0.0f;
            float hole_mask = (hole_r > 0.0f) ? smoothstep(hole_r - 0.06f, hole_r + 0.08f, r) : 1.0f;
            val *= hole_mask;
            float thresh = mixf(0.16f, 0.74f, smoothstep(0.05f, 0.95f, prog));
            if (val > thresh) {
                float norm = clampf((val - thresh) / (1.0f - thresh + 1e-4f), 0.0f, 1.0f);
                if (norm > 0.72f && beat <= 6) blend_over_f(out, 1.0f, 1.0f, 1.0f, 1.0f);
                else if (norm > 0.44f && beat <= 8) blend_over_f(out, c_gold.x, c_gold.y, c_gold.z, 1.0f);
                else if (norm > 0.18f && beat <= 10) blend_over_f(out, c_main.x, c_main.y, c_main.z, 1.0f);
                else blend_over_f(out, c_edge.x, c_edge.y, c_edge.z, 0.96f);
            }
            return out;
        }
    }

    // Mode 1: Pure C++17 Procedural Sakuga Beat Sheet
    if (arch == SakugaArchetype::Bolt) {
        const float gy = 0.64f;
        Vec2 nodes[7];
        nodes[0] = {0.06f * (hash11(1u, bp.seed) - 0.5f), -1.02f};
        nodes[6] = {0.0f, gy};
        auto disp = [&](int idx, float amp) { return (hash11(static_cast<uint32_t>(idx), bp.seed) - 0.5f) * 2.0f * amp; };
        nodes[3] = {disp(10, 0.24f), mixf(nodes[0].y, nodes[6].y, 0.50f)};
        nodes[1] = {mixf(nodes[0].x, nodes[3].x, 0.35f) + disp(11, 0.18f), mixf(nodes[0].y, nodes[3].y, 0.42f)};
        nodes[2] = {mixf(nodes[0].x, nodes[3].x, 0.72f) + disp(12, 0.18f), mixf(nodes[0].y, nodes[3].y, 0.75f)};
        nodes[4] = {mixf(nodes[3].x, nodes[6].x, 0.36f) + disp(13, 0.16f), mixf(nodes[3].y, nodes[6].y, 0.38f)};
        nodes[5] = {mixf(nodes[3].x, nodes[6].x, 0.74f) + disp(14, 0.12f), mixf(nodes[3].y, nodes[6].y, 0.74f)};

        Vec2 f1a = nodes[1], f1b{nodes[1].x - 0.32f - 0.16f * hash11(21u, bp.seed), nodes[1].y + 0.28f};
        Vec2 f2a = nodes[2], f2b{nodes[2].x + 0.34f + 0.16f * hash11(22u, bp.seed), nodes[2].y + 0.28f};

        if (beat <= 1) {
            float t = (beat == 0) ? 0.0f : 1.0f;
            float bw = mixf(0.016f, 0.032f, t);
            if (p.y <= gy && std::fabs(p.x) < bw) {
                blend_over_f(out, c_main.x, c_main.y, c_main.z, 0.85f);
                if (std::fabs(p.x) < bw * 0.45f) blend_over_f(out, 1.0f, 1.0f, 1.0f, 1.0f);
            }
            float rx = mixf(0.55f, 0.24f, t), ry = rx * 0.32f;
            float er = std::sqrt((p.x / rx) * (p.x / rx) + ((p.y - gy) / ry) * ((p.y - gy) / ry));
            if (std::fabs(er - 1.0f) < 0.14f) blend_over_f(out, c_main.x, c_main.y, c_main.z, 1.0f);
            float ds = sd_star4(p, {0.0f, gy}, mixf(0.18f, 0.34f, t), mixf(0.10f, 0.20f, t), 0.55f);
            if (ds < 0.0f) blend_over_f(out, 1.0f, 1.0f, 1.0f, 1.0f);
            return out;
        }
        if (beat == 2) {
            out = {0.04f, 0.02f, 0.08f, 1.0f};
            float dmin = 99.0f;
            for (int i = 0; i < 6; ++i) {
                float w = mixf(0.13f, 0.055f, static_cast<float>(i) / 6.0f);
                dmin = std::min(dmin, sd_segment(p, {nodes[i].x * 1.15f, nodes[i].y}, {nodes[i + 1].x * 1.15f, nodes[i + 1].y}) - w);
            }
            dmin = std::min(dmin, sd_segment(p, f1a * 1.15f, f1b * 1.15f) - 0.042f);
            dmin = std::min(dmin, sd_segment(p, f2a * 1.15f, f2b * 1.15f) - 0.042f);
            float d_slash = sd_segment(p, {-0.88f, gy}, {0.88f, gy}) - 0.032f;
            float d_star = sd_star4(p, {0.0f, gy}, 0.62f, 0.42f, 0.48f);
            if (dmin < 0.0f || d_slash < 0.0f || d_star < 0.0f) out = {1.0f, 1.0f, 1.0f, 1.0f};
            return out;
        }

        float prog = clampf(static_cast<float>(beat - 3) / 10.0f, 0.0f, 1.0f);
        bool is_peak = (beat <= 4);
        float scale_w = is_peak ? (beat == 3 ? 1.0f : 0.88f) : mixf(0.80f, 0.0f, smoothstep(0.0f, 0.72f, prog));
        if (scale_w > 0.02f) {
            float d_bolt = 99.0f;
            for (int i = 0; i < 6; ++i) {
                float jx = (beat >= 5) ? (hash11(static_cast<uint32_t>(i * 13 + beat), bp.seed) - 0.5f) * 0.05f : 0.0f;
                float w = mixf(0.11f, 0.045f, static_cast<float>(i) / 6.0f) * scale_w;
                d_bolt = std::min(d_bolt, sd_segment(p, {nodes[i].x + jx, nodes[i].y}, {nodes[i + 1].x + jx, nodes[i + 1].y}) - w);
            }
            if (beat <= 7) {
                float fw = 0.036f * scale_w;
                d_bolt = std::min(d_bolt, sd_segment(p, f1a, f1b) - fw);
                d_bolt = std::min(d_bolt, sd_segment(p, f2a, f2b) - fw);
            }
            bool bitten = false;
            if (beat >= 5) {
                float hr = mixf(0.05f, 0.26f, smoothstep(0.1f, 0.8f, prog));
                for (int h = 1; h <= 5; ++h) {
                    if (len2(p - nodes[h]) < hr) { bitten = true; break; }
                }
            }
            if (!bitten) {
                if (d_bolt < 0.038f && d_bolt >= 0.0f) blend_over_f(out, c_edge.x, c_edge.y, c_edge.z, 1.0f);
                else if (d_bolt < 0.0f) {
                    if (d_bolt < -0.028f * scale_w) blend_over_f(out, 1.0f, 1.0f, 1.0f, 1.0f);
                    else blend_over_f(out, c_main.x, c_main.y, c_main.z, 1.0f);
                }
            }
        }
        float rx = mixf(0.28f, 0.88f, smoothstep(0.0f, 0.85f, prog)), ry = rx * 0.28f;
        float er = std::sqrt((p.x / rx) * (p.x / rx) + ((p.y - gy) / ry) * ((p.y - gy) / ry));
        float ring_t = mixf(0.16f, 0.03f, prog);
        float ang = std::atan2((p.y - gy) / ry, p.x / rx);
        bool ring_gap = (beat >= 6) && (std::sin(ang * 3.0f + 0.7f) > mixf(0.8f, -0.6f, prog));
        if (!ring_gap && std::fabs(er - 1.0f) < ring_t && beat <= 11) {
            if (is_peak) blend_over_f(out, 1.0f, 1.0f, 1.0f, 1.0f);
            else blend_over_f(out, c_main.x, c_main.y, c_main.z, 1.0f);
        }
        if (beat <= 6) {
            float sp = static_cast<float>(beat - 3) / 3.0f;
            float ds = sd_star4(p, {0.0f, gy}, mixf(0.46f, 0.12f, sp), mixf(0.32f, 0.08f, sp), 0.50f);
            if (ds < 0.0f) blend_over_f(out, ds < -0.04f ? 1.0f : c_gold.x, ds < -0.04f ? 1.0f : c_gold.y, ds < -0.04f ? 1.0f : c_gold.z, 1.0f);
        }
        return out;
    }

    if (arch == SakugaArchetype::Slash) {
        if (beat <= 1) {
            float t = (beat == 0) ? 0.0f : 1.0f;
            float ds = sd_star4(p, {-0.54f, -0.46f}, mixf(0.18f, 0.36f, t), mixf(0.12f, 0.24f, t), 0.45f, -0.6f);
            if (ds < 0.0f) blend_over_f(out, 1.0f, 1.0f, 1.0f, 1.0f);
            else if (ds < 0.032f) blend_over_f(out, c_main.x, c_main.y, c_main.z, 1.0f);
            return out;
        }
        if (beat == 2) {
            out = {0.05f, 0.02f, 0.05f, 1.0f};
            float d_out = len2(p - Vec2{-0.06f, 0.04f}) - 0.78f;
            float d_in  = len2(p - Vec2{-0.26f, -0.08f}) - 0.56f;
            float d_cres = std::max(d_out, -d_in);
            float d_needle = sd_segment(p, {-0.88f, -0.45f}, {0.86f, 0.42f}) - 0.025f;
            if (d_cres < 0.0f || d_needle < 0.0f) out = {1.0f, 1.0f, 1.0f, 1.0f};
            return out;
        }
        float prog = clampf(static_cast<float>(beat - 3) / 10.0f, 0.0f, 1.0f);
        float rad_out = mixf(0.74f, 0.80f, prog);
        float shift_in = mixf(0.19f, 0.05f, prog);
        float d_out = len2(p - Vec2{-0.04f, 0.02f}) - rad_out;
        float d_in  = len2(p - Vec2{-0.04f - shift_in, 0.02f - shift_in * 0.4f}) - (rad_out - mixf(0.16f, 0.04f, prog));
        float d_cres = std::max(d_out, -d_in);
        bool bitten = false;
        if (beat >= 5) {
            float hr = mixf(0.05f, 0.25f, smoothstep(0.1f, 0.85f, prog));
            const Vec2 holes[4] = {{0.10f, -0.58f}, {0.56f, -0.18f}, {0.52f, 0.34f}, {0.04f, 0.62f}};
            for (int h = 0; h < 4; ++h) {
                if (len2(p - holes[h]) < hr) { bitten = true; break; }
            }
        }
        if (!bitten && beat <= 12) {
            if (d_cres < 0.032f && d_cres >= 0.0f) blend_over_f(out, 1.0f, 1.0f, 1.0f, 1.0f);
            else if (d_cres < 0.0f) {
                if (d_cres < -0.09f && beat <= 6) blend_over_f(out, c_gold.x, c_gold.y, c_gold.z, 1.0f);
                else if (d_cres < -0.025f) blend_over_f(out, c_main.x, c_main.y, c_main.z, 1.0f);
                else blend_over_f(out, c_edge.x, c_edge.y, c_edge.z, 1.0f);
            }
        }
        if (beat <= 5) {
            float sp = static_cast<float>(beat - 3) / 2.0f;
            float ds = sd_star4(p, {0.46f, 0.14f}, mixf(0.42f, 0.12f, sp), mixf(0.22f, 0.06f, sp), 0.45f, 0.3f);
            if (ds < 0.0f) blend_over_f(out, 1.0f, 1.0f, 1.0f, 1.0f);
        }
        return out;
    }

    if (arch == SakugaArchetype::HitSpark) {
        if (beat <= 1) {
            float r = len2(p);
            if (r < 0.16f) blend_over_f(out, c_gold.x, c_gold.y, c_gold.z, 1.0f);
            if (r < 0.10f) blend_over_f(out, 1.0f, 1.0f, 1.0f, 1.0f);
            return out;
        }
        if (beat == 2) {
            out = {0.06f, 0.02f, 0.03f, 1.0f};
            float d1 = sd_star4(p, {0.0f, 0.0f}, 0.92f, 0.44f, 0.42f, -0.38f);
            float d2 = sd_star4(p, {0.0f, 0.0f}, 0.56f, 0.56f, 0.50f, 0.42f);
            float dn = sd_segment(p, {-0.92f, 0.36f}, {0.92f, -0.36f}) - 0.028f;
            if (d1 < 0.0f || d2 < 0.0f || dn < 0.0f) out = {1.0f, 1.0f, 1.0f, 1.0f};
            return out;
        }
        bool is_peak = (beat <= 4);
        if (beat <= 9) {
            float rp = static_cast<float>(beat - 3) / 6.0f;
            float rad = mixf(0.32f, 0.86f, smoothstep(0.0f, 1.0f, rp));
            float r = len2(p), ang = std::atan2(p.y, p.x);
            bool gap = (beat >= 6) && (std::sin(ang * 4.0f + 1.1f) > mixf(0.6f, -0.4f, rp));
            if (!gap && std::fabs(r - rad) < mixf(0.075f, 0.018f, rp)) {
                if (is_peak) blend_over_f(out, 1.0f, 1.0f, 1.0f, 1.0f);
                else blend_over_f(out, c_gold.x, c_gold.y, c_gold.z, 1.0f);
            }
        }
        if (beat <= 8) {
            float cp = static_cast<float>(beat - 3) / 5.0f;
            float d = sd_star4(p, {0.0f, 0.0f}, mixf(0.84f, 0.22f, cp), mixf(0.46f, 0.14f, cp), 0.48f, -0.38f);
            float df = std::min(d, len2(p) - mixf(0.28f, 0.05f, cp));
            bool bitten = (beat >= 5) && (len2(p) < mixf(0.08f, 0.28f, (beat - 5) / 3.0f));
            if (!bitten) {
                if (df < 0.04f && df >= 0.0f) blend_over_f(out, c_edge.x, c_edge.y, c_edge.z, 1.0f);
                else if (df < 0.0f) {
                    if (df < -0.07f && is_peak) blend_over_f(out, 1.0f, 1.0f, 1.0f, 1.0f);
                    else if (df < -0.025f) blend_over_f(out, c_gold.x, c_gold.y, c_gold.z, 1.0f);
                    else blend_over_f(out, c_main.x, c_main.y, c_main.z, 1.0f);
                }
            }
        }
        if (beat >= 4 && beat <= 12) {
            float sp = static_cast<float>(beat - 4) / 8.0f;
            const float angles[7] = {-0.38f, -0.15f, -0.68f, 2.75f, 2.40f, 0.85f, -1.75f};
            const float speeds[7] = {0.88f, 0.65f, 0.74f, 0.62f, 0.48f, 0.55f, 0.52f};
            for (int i = 0; i < 7; ++i) {
                float a = angles[i];
                float dist = 0.16f + speeds[i] * smoothstep(0.0f, 1.0f, sp);
                Vec2 tip{std::cos(a) * dist, std::sin(a) * dist};
                float len = mixf(0.24f, 0.03f, sp);
                float d = sd_segment(p, tip, {tip.x - std::cos(a) * len, tip.y - std::sin(a) * len}) - mixf(0.040f, 0.010f, sp);
                if (d < 0.0f) blend_over_f(out, sp < 0.4f ? 1.0f : c_main.x, sp < 0.4f ? c_gold.y : c_main.y, sp < 0.4f ? 0.5f : c_main.z, 1.0f);
            }
        }
        return out;
    }

    // SakugaArchetype::Burst
    if (beat <= 1) {
        float t = (beat == 0) ? 0.0f : 1.0f;
        float rad = mixf(0.24f, 0.16f, t);
        float r = len2(p);
        if (r < rad) blend_over_f(out, c_main.x, c_main.y, c_main.z, 1.0f);
        if (r < rad * 0.72f) blend_over_f(out, c_gold.x, c_gold.y, c_gold.z, 1.0f);
        if (r < rad * 0.40f) blend_over_f(out, 1.0f, 1.0f, 1.0f, 1.0f);
        return out;
    }
    if (beat == 2) {
        out = {0.06f, 0.02f, 0.02f, 1.0f};
        float r = len2(p);
        float ang = std::atan2(p.y, p.x);
        float spikes = std::pow(0.5f + 0.5f * std::cos(ang * 8.0f), 4.0f) * 0.48f;
        if (r < 0.42f + spikes) out = {1.0f, 1.0f, 1.0f, 1.0f};
        return out;
    }
    float prog = clampf(static_cast<float>(beat - 3) / 10.0f, 0.0f, 1.0f);
    const Vec2 puffs[5] = {{0.0f, -0.05f}, {-0.26f, -0.18f}, {0.28f, -0.10f}, {-0.18f, 0.24f}, {0.22f, 0.22f}};
    const float prads[5] = {0.52f, 0.36f, 0.32f, 0.26f, 0.24f};
    float d_puff = 99.0f;
    float sc = mixf(0.82f, 1.18f, smoothstep(0.0f, 0.7f, prog));
    for (int i = 0; i < 5; ++i) {
        d_puff = std::min(d_puff, len2(p - puffs[i] * sc) - prads[i] * sc);
    }
    bool bitten = false;
    if (beat >= 5) {
        float hr = mixf(0.06f, 0.36f, smoothstep(0.1f, 0.9f, prog));
        for (int i = 0; i < 4; ++i) {
            if (len2(p - puffs[i] * (0.65f + 0.35f * prog)) < hr * (i == 0 ? 1.15f : 0.75f)) { bitten = true; break; }
        }
    }
    if (!bitten && beat <= 12) {
        if (d_puff < 0.032f && d_puff >= 0.0f) blend_over_f(out, c_edge.x, c_edge.y, c_edge.z, 1.0f);
        else if (d_puff < 0.0f) {
            if (d_puff < -0.18f && beat <= 6) blend_over_f(out, 1.0f, 1.0f, 1.0f, 1.0f);
            else if (d_puff < -0.08f && beat <= 8) blend_over_f(out, c_gold.x, c_gold.y, c_gold.z, 1.0f);
            else blend_over_f(out, c_main.x, c_main.y, c_main.z, 1.0f);
        }
    }
    return out;
}

void render_one_frame(const VfxBlueprint& bp, int fi, uint8_t* out_cell) {
    static constexpr float BAYER4[4][4] = {
        { 0.0f/16.0f,  8.0f/16.0f,  2.0f/16.0f, 10.0f/16.0f},
        {12.0f/16.0f,  4.0f/16.0f, 14.0f/16.0f,  6.0f/16.0f},
        { 3.0f/16.0f, 11.0f/16.0f,  1.0f/16.0f,  9.0f/16.0f},
        {15.0f/16.0f,  7.0f/16.0f, 13.0f/16.0f,  5.0f/16.0f}
    };

    const int cell = bp.cell;
    const bool contact = fi == bp.contact_frame;
    const float t = (contact && bp.contact_phase >= 0.0f) ? bp.contact_phase
        : ((static_cast<float>(fi) + (bp.loop ? 0.0f : 0.5f)) / static_cast<float>(bp.frames));

    if (bp.style == FF_VFX_STYLE_SAKUGA) {
        const int beat = (contact && bp.contact_beat >= 0) ? bp.contact_beat : sakuga_beat(fi, bp.frames);
        for (int y = 0; y < cell; ++y) {
            for (int x = 0; x < cell; ++x) {
                float fx = (static_cast<float>(x) + 0.5f) / static_cast<float>(cell);
                float fy = (static_cast<float>(y) + 0.5f) / static_cast<float>(cell);
                Vec2 p{(fx - bp.pivot.x) * 2.0f, (fy - bp.pivot.y) * 2.0f};
                RGBAf c = eval_sakuga_pixel(bp, p, beat);
                size_t idx = (static_cast<size_t>(y) * cell + x) * 4;
                out_cell[idx + 0] = static_cast<uint8_t>(clampf(c.r * 255.0f + 0.5f, 0.0f, 255.0f));
                out_cell[idx + 1] = static_cast<uint8_t>(clampf(c.g * 255.0f + 0.5f, 0.0f, 255.0f));
                out_cell[idx + 2] = static_cast<uint8_t>(clampf(c.b * 255.0f + 0.5f, 0.0f, 255.0f));
                out_cell[idx + 3] = static_cast<uint8_t>(clampf(c.a * 255.0f + 0.5f, 0.0f, 255.0f));
            }
        }
        if (bp.outline) apply_optional_outline(out_cell, cell);
        return;
    }

    const int ss = (bp.style == FF_VFX_STYLE_PIXEL) ? 1 : 2;
    const float inv_ss = 1.0f / static_cast<float>(ss * ss);

    for (int y = 0; y < cell; ++y) {
        for (int x = 0; x < cell; ++x) {
            float sr = 0.0f, sg = 0.0f, sb = 0.0f, sa = 0.0f;
            for (int sy = 0; sy < ss; ++sy) {
                for (int sx = 0; sx < ss; ++sx) {
                    float fx = (static_cast<float>(x) + (static_cast<float>(sx) + 0.5f) / static_cast<float>(ss)) / static_cast<float>(cell);
                    float fy = (static_cast<float>(y) + (static_cast<float>(sy) + 0.5f) / static_cast<float>(ss)) / static_cast<float>(cell);
                    Vec2 p{(fx - bp.pivot.x) * 2.0f, (fy - bp.pivot.y) * 2.0f};
                    float r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;
                    composite_pixel(bp, p, t, r, g, b, a);
                    sr += r; sg += g; sb += b; sa += a;
                }
            }
            sr *= inv_ss; sg *= inv_ss; sb *= inv_ss; sa *= inv_ss;

            if (bp.style == FF_VFX_STYLE_PIXEL) {
                float bayer = BAYER4[y & 3][x & 3] - 0.5f;
                if (sa + bayer * 0.22f < 0.16f) {
                    sr = sg = sb = sa = 0.0f;
                } else {
                    // Clean 6-level pixel quantization with Bayer dithering (keeps bright glowing colors crisp)
                    auto quant = [&](float c) {
                        return clampf(std::floor(clampf(c + bayer * 0.12f, 0.0f, 1.0f) * 5.0f + 0.5f) / 5.0f, 0.0f, 1.0f);
                    };
                    sr = quant(sr);
                    sg = quant(sg);
                    sb = quant(sb);
                    sa = clampf(std::floor(clampf(sa + bayer * 0.14f, 0.0f, 1.0f) * 4.0f + 0.5f) / 4.0f, 0.0f, 1.0f);
                }
            }

            size_t idx = (static_cast<size_t>(y) * cell + x) * 4;
            out_cell[idx + 0] = static_cast<uint8_t>(clampf(sr * 255.0f + 0.5f, 0.0f, 255.0f));
            out_cell[idx + 1] = static_cast<uint8_t>(clampf(sg * 255.0f + 0.5f, 0.0f, 255.0f));
            out_cell[idx + 2] = static_cast<uint8_t>(clampf(sb * 255.0f + 0.5f, 0.0f, 255.0f));
            out_cell[idx + 3] = static_cast<uint8_t>(clampf(sa * 255.0f + 0.5f, 0.0f, 255.0f));
        }
    }

    if (bp.outline) {
        apply_optional_outline(out_cell, cell);
    }
}

bool mkdir_p_cpp(const std::string& path) {
    if (path.empty()) return false;
    std::string tmp = path;
    for (size_t i = 1; i <= tmp.size(); ++i) {
        if (i == tmp.size() || tmp[i] == '/') {
            std::string sub = tmp.substr(0, i);
            if (mkdir(sub.c_str(), 0755) != 0) {
                struct stat st{};
                if (errno != EEXIST || stat(sub.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
                    return false;
                }
            }
        }
    }
    return true;
}

void write_vfx_preview_html(const std::string& path, const VfxBlueprint& bp, const std::string& img_file) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    const char* style_name = (bp.style == FF_VFX_STYLE_PIXEL) ? "pixel"
                           : (bp.style == FF_VFX_STYLE_CEL ? "cel"
                           : (bp.style == FF_VFX_STYLE_SAKUGA ? "sakuga" : "smooth"));
    const char* blend_name = (bp.blend == FF_VFX_BLEND_ADD) ? "lighter" : "source-over";
    std::fprintf(f,
        "<!DOCTYPE html>\n<html lang=\"zh-CN\">\n<head>\n<meta charset=\"UTF-8\"/>\n"
        "<title>Field-Forge VFX · %s</title>\n"
        "<style>\n"
        "body{margin:0;background:#0b0e17;color:#eef2fc;font-family:-apple-system,BlinkMacSystemFont,'PingFang SC',sans-serif;padding:20px;}\n"
        "h1{margin:0 0 6px;font-size:20px;color:#fbbf24;}.sub{color:#94a3b8;font-size:13px;margin-bottom:14px;}\n"
        ".row{display:flex;gap:18px;flex-wrap:wrap;align-items:flex-start;}\n"
        ".card{background:#131826;border:1px solid #2a3452;border-radius:12px;padding:14px;}\n"
        ".bar{display:flex;gap:8px;flex-wrap:wrap;margin-bottom:10px;align-items:center;}\n"
        "button{background:#192033;color:#eef2fc;border:1px solid #2a3452;border-radius:8px;padding:6px 12px;font-size:12px;cursor:pointer;}\n"
        "button.active{background:#1d3c64;border-color:#38bdf8;font-weight:600;}\n"
        "canvas{border-radius:10px;border:1px solid #2a3452;display:block;}\n"
        ".sheet{max-width:640px;height:auto;border:1px solid #2a3452;border-radius:8px;background:#090c14;image-rendering:pixelated;}\n"
        "</style>\n</head>\n<body>\n"
        "<h1>%s (%s)</h1>\n"
        "<div class=\"sub\">%dx%d grid · %d frames · %dpx · %d fps · style=%s · blend=%s · contact_frame=%d</div>\n"
        "<div class=\"row\">\n"
        "  <div class=\"card\">\n"
        "    <div class=\"bar\">\n"
        "      <button id=\"bPlay\" class=\"active\" onclick=\"playing=!playing;this.classList.toggle('active',playing)\">播放/暂停</button>\n"
        "      <button id=\"bBlend\" class=\"active\" onclick=\"toggleBlend()\">混合：%s</button>\n"
        "      <button id=\"bBg\" onclick=\"cycleBg()\">背景：深空</button>\n"
        "      <button id=\"bZoom\" onclick=\"cycleZoom()\">缩放：4x</button>\n"
        "    </div>\n"
        "    <canvas id=\"cv\" width=\"320\" height=\"320\"></canvas>\n"
        "    <div class=\"sub\" id=\"info\" style=\"margin-top:8px;\"></div>\n"
        "  </div>\n"
        "  <div class=\"card\">\n"
        "    <div class=\"sub\">完整序列帧图集 (%s)</div>\n"
        "    <img class=\"sheet\" src=\"%s\"/>\n"
        "  </div>\n"
        "</div>\n"
        "<script>\n"
        "const CFG={img:%c%s%c,cell:%d,cols:%d,rows:%d,frames:%d,fps:%d,contact:%d,pixel:%s};\n"
        "let playing=true,blend='%s',bgMode=0,zoom=4,frame=0,acc=0,last=performance.now();\n"
        "const cv=document.getElementById('cv'),ctx=cv.getContext('2d'),im=new Image();\n"
        "im.src=CFG.img;\n"
        "function toggleBlend(){blend=(blend==='lighter')?'source-over':'lighter';document.getElementById('bBlend').textContent='混合：'+(blend==='lighter'?'Additive':'Alpha');}\n"
        "function cycleBg(){bgMode=(bgMode+1)%%3;document.getElementById('bBg').textContent='背景：'+['深空','暗石板','棋盘格'][bgMode];}\n"
        "function cycleZoom(){zoom=zoom===4?2:(zoom===2?6:4);document.getElementById('bZoom').textContent='缩放：'+zoom+'x';}\n"
        "function drawBg(){\n"
        "  if(bgMode===0){ctx.fillStyle='#090c14';ctx.fillRect(0,0,320,320);}\n"
        "  else if(bgMode===1){ctx.fillStyle='#1f2636';ctx.fillRect(0,0,320,320);}\n"
        "  else{for(let y=0;y<320;y+=16)for(let x=0;x<320;x+=16){ctx.fillStyle=((x+y)/16)%%2?'#1b2030':'#283044';ctx.fillRect(x,y,16,16);}}\n"
        "}\n"
        "function loop(ts){\n"
        "  const dt=Math.min(0.05,(ts-last)/1000);last=ts;\n"
        "  if(playing){acc+=dt*CFG.fps;if(acc>=1){frame=(frame+Math.floor(acc))%%CFG.frames;acc%%=1;}}\n"
        "  ctx.globalCompositeOperation='source-over';drawBg();\n"
        "  if(im.complete){\n"
        "    const col=frame%%CFG.cols,row=Math.floor(frame/CFG.cols),sz=CFG.cell*zoom;\n"
        "    ctx.imageSmoothingEnabled=!CFG.pixel;ctx.globalCompositeOperation=blend;\n"
        "    ctx.drawImage(im,col*CFG.cell,row*CFG.cell,CFG.cell,CFG.cell,160-sz/2,160-sz/2,sz,sz);\n"
        "  }\n"
        "  document.getElementById('info').textContent=`帧 ${frame+1}/${CFG.frames}`+(frame===CFG.contact?'  ★ 打击判定帧':'');\n"
        "  requestAnimationFrame(loop);\n"
        "}\n"
        "requestAnimationFrame(loop);\n"
        "</script>\n</body>\n</html>\n",
        bp.id.c_str(), bp.display_zh.c_str(), bp.id.c_str(),
        bp.cols, bp.rows, bp.frames, bp.cell, bp.fps, style_name,
        bp.blend == FF_VFX_BLEND_ADD ? "add" : "alpha", bp.contact_frame,
        bp.blend == FF_VFX_BLEND_ADD ? "Additive" : "Alpha",
        img_file.c_str(), img_file.c_str(),
        '"', img_file.c_str(), '"', bp.cell, bp.cols, bp.rows, bp.frames, bp.fps, bp.contact_frame,
        bp.style == FF_VFX_STYLE_PIXEL ? "true" : "false",
        blend_name);
    std::fclose(f);
}

int execute_vfx_build(VfxBlueprint& bp, const FFVfxOptions* opt) {
    int source_frames = bp.frames;
    int source_contact = bp.contact_frame;
    if (opt) {
        if (opt->cell > 0) bp.cell = opt->cell;
        if (opt->frames > 0) bp.frames = opt->frames;
        if (opt->cols > 0 && opt->rows > 0) {
            bp.cols = opt->cols;
            bp.rows = opt->rows;
            if (opt->frames <= 0) bp.frames = bp.cols * bp.rows;
        }
        if (opt->style >= 0) bp.style = opt->style;
        if (opt->outline >= 0) bp.outline = (opt->outline != 0);
        if (opt->blend >= 0) bp.blend = opt->blend;
        if (opt->name_override && opt->name_override[0]) bp.id = opt->name_override;
        if (opt->mask_path && opt->mask_path[0]) bp.mask_path = opt->mask_path;
        if (opt->seed > 0) {
            bp.seed = opt->seed;
            for (auto& L : bp.layers) L.seed = opt->seed;
        }
        if (opt->has_angle) {
            bp.angle_deg = opt->angle_deg;
            for (auto& L : bp.layers) L.angle_deg = opt->angle_deg;
        }
        if (opt->color_override && opt->color_override[0]) {
            Vec3 ov{};
            if (parse_hex_rgb(opt->color_override, ov)) {
                for (auto& L : bp.layers) {
                    L.color = ov;
                    L.core_color = derive_core_color(ov);
                    L.edge_color = derive_edge_color(ov);
                }
            }
        }
    }

    if (!bp.mask_path.empty()) {
        if (!bp.mask.load_file(bp.mask_path.c_str())) {
            std::fprintf(stderr, "WARN: cannot load mask '%s', falling back to procedural sakuga/vector mode\n", bp.mask_path.c_str());
        }
    }
    // Preserve Sakuga's default 14-beat preset, but never replace an authored hit.
    if (bp.style == FF_VFX_STYLE_SAKUGA && source_frames == 12 && !bp.contact_authored) {
        source_frames = 14;
        source_contact = 2;
        if ((!opt || opt->frames <= 0) && bp.frames == 12) {
            bp.frames = 14;
            bp.fps = 18;
        }
    }

    bp.cell = std::max(16, std::min(256, bp.cell));
    bp.frames = std::max(1, std::min(64, bp.frames));
    if (bp.cols <= 0 || bp.rows <= 0) {
        bp.cols = bp.frames;
        bp.rows = 1;
    }
    if (bp.cols * bp.rows < bp.frames) {
        bp.rows = (bp.frames + bp.cols - 1) / bp.cols;
    }
    if (source_contact < 0) source_contact = bp.loop ? 0 : source_frames / 3;
    if (source_contact >= source_frames) {
        std::fprintf(stderr, "ERROR: %s contact_frame %d is outside its source clip of %d frames (zero-based)\n",
                     bp.id.c_str(), source_contact, source_frames);
        return 1;
    }
    bp.contact_frame = source_contact;
    if (bp.frames != source_frames) {
        // Place the event in its output time bin and render the same source
        // pose at that index. Merely clamping the marker can land on a fade.
        if (bp.style == FF_VFX_STYLE_SAKUGA) {
            bp.contact_beat = sakuga_beat(source_contact, source_frames);
            bp.contact_frame = 0;
            while (bp.contact_frame + 1 < bp.frames &&
                   sakuga_beat(bp.contact_frame + 1, bp.frames) <= bp.contact_beat)
                ++bp.contact_frame;
        } else {
            const int phase_twice = 2 * source_contact + (bp.loop ? 0 : 1);
            bp.contact_phase = static_cast<float>(phase_twice) / static_cast<float>(2 * source_frames);
            bp.contact_frame = phase_twice * bp.frames / (2 * source_frames);
        }
    }

    std::string out_dir = (opt && opt->out_dir && opt->out_dir[0]) ? opt->out_dir : "dist_fx";
    if (!mkdir_p_cpp(out_dir)) {
        std::fprintf(stderr, "ERROR: cannot create output directory %s\n", out_dir.c_str());
        return 1;
    }

    const int sheet_w = bp.cols * bp.cell;
    const int sheet_h = bp.rows * bp.cell;
    std::vector<uint8_t> sheet(static_cast<size_t>(sheet_w) * sheet_h * 4, 0);
    std::vector<std::vector<uint8_t>> frame_bufs(static_cast<size_t>(bp.frames));
    for (int i = 0; i < bp.frames; ++i) {
        frame_bufs[static_cast<size_t>(i)].resize(static_cast<size_t>(bp.cell) * bp.cell * 4, 0);
    }

    // Parallel frame rendering via C++17 std::thread
    int n_threads = static_cast<int>(std::thread::hardware_concurrency());
    if (const char* env_t = std::getenv("FF_THREADS")) {
        int et = std::atoi(env_t);
        if (et > 0) n_threads = et;
    }
    n_threads = std::max(1, std::min(n_threads, bp.frames));

    std::vector<std::thread> workers;
    workers.reserve(static_cast<size_t>(n_threads));
    for (int ti = 0; ti < n_threads; ++ti) {
        workers.emplace_back([&, ti]() {
            for (int fi = ti; fi < bp.frames; fi += n_threads) {
                render_one_frame(bp, fi, frame_bufs[static_cast<size_t>(fi)].data());
            }
        });
    }
    for (auto& w : workers) w.join();

    int edge_frames = 0, empty_frames = 0;
    for (int fi = 0; fi < bp.frames; ++fi) {
        const uint8_t* cell_px = frame_bufs[static_cast<size_t>(fi)].data();
        bool visible = false, edge = false;
        for (int y = 0; y < bp.cell; ++y) {
            for (int x = 0; x < bp.cell; ++x) {
                if (cell_px[(static_cast<size_t>(y) * bp.cell + x) * 4 + 3] > 18) {
                    visible = true;
                    if (x == 0 || y == 0 || x == bp.cell - 1 || y == bp.cell - 1) edge = true;
                }
            }
        }
        if (!visible) ++empty_frames;
        if (edge) ++edge_frames;

        int col = fi % bp.cols;
        int row = fi / bp.cols;
        ff_blit_rgba(sheet.data(), sheet_w, sheet_h, cell_px, bp.cell, bp.cell, col * bp.cell, row * bp.cell, 0);
    }

    std::string img_name = bp.id + ".png";
    std::string img_path = out_dir + "/" + img_name;
    if (ff_write_png_rgba(img_path.c_str(), sheet.data(), sheet_w, sheet_h) != 0) {
        std::fprintf(stderr, "ERROR: cannot write %s\n", img_path.c_str());
        return 1;
    }

    const char* style_str = (bp.style == FF_VFX_STYLE_PIXEL) ? "pixel"
                          : (bp.style == FF_VFX_STYLE_CEL ? "cel"
                          : (bp.style == FF_VFX_STYLE_SAKUGA ? "sakuga" : "smooth"));
    const char* blend_str = (bp.blend == FF_VFX_BLEND_ADD) ? "add" : "alpha";
    int piv_x = static_cast<int>(std::round(bp.pivot.x * static_cast<float>(bp.cell)));
    int piv_y = static_cast<int>(std::round(bp.pivot.y * static_cast<float>(bp.cell)));
    int hitstop_ms = (bp.style == FF_VFX_STYLE_SAKUGA) ? 65 : 0;

    // Write <id>_fx.json
    std::string json_path = out_dir + "/" + bp.id + "_fx.json";
    if (FILE* jf = std::fopen(json_path.c_str(), "wb")) {
        std::fprintf(jf,
            "{\n"
            "  \"id\": \"%s\",\n"
            "  \"category\": \"vfx\",\n"
            "  \"sheet\": \"%s\",\n"
            "  \"style\": \"%s\",\n"
            "  \"blend\": \"%s\",\n"
            "  \"outline\": %s,\n"
            "  \"seed\": %u,\n"
            "  \"angle_deg\": %.1f,\n"
            "  \"mask\": \"%s\",\n"
            "  \"cell\": %d,\n"
            "  \"cols\": %d,\n"
            "  \"rows\": %d,\n"
            "  \"frames\": %d,\n"
            "  \"fps\": %d,\n"
            "  \"loop\": %s,\n"
            "  \"pivot\": [%d, %d],\n"
            "  \"contact_frame\": %d,\n"
            "  \"hitstop_ms\": %d,\n"
            "  \"critic\": {\"edge_frames\": %d, \"empty_frames\": %d}\n"
            "}\n",
            bp.id.c_str(), img_name.c_str(), style_str, blend_str,
            bp.outline ? "true" : "false",
            bp.seed, bp.angle_deg, bp.mask.valid() ? bp.mask_path.c_str() : "",
            bp.cell, bp.cols, bp.rows, bp.frames, bp.fps,
            bp.loop ? "true" : "false", piv_x, piv_y, bp.contact_frame, hitstop_ms,
            edge_frames, empty_frames);
        std::fclose(jf);
    }

    // Write <id>_manifest.lua
    std::string lua_path = out_dir + "/" + bp.id + "_manifest.lua";
    if (FILE* lf = std::fopen(lua_path.c_str(), "wb")) {
        std::fprintf(lf,
            "-- Auto-compiled by Field-Forge C++17 VFX Core\n"
            "return {\n"
            "  id = \"%s\",\n"
            "  sheet = \"%s\",\n"
            "  style = \"%s\",\n"
            "  blend = \"%s\",\n"
            "  seed = %u,\n"
            "  angle_deg = %.1f,\n"
            "  cell = %d,\n"
            "  cols = %d,\n"
            "  rows = %d,\n"
            "  frames = %d,\n"
            "  fps = %d,\n"
            "  loop = %s,\n"
            "  pivot = { %d, %d },\n"
            "  contact_frame = %d,\n"
            "  hitstop_ms = %d,\n"
            "}\n",
            bp.id.c_str(), img_name.c_str(), style_str, blend_str,
            bp.seed, bp.angle_deg,
            bp.cell, bp.cols, bp.rows, bp.frames, bp.fps,
            bp.loop ? "true" : "false", piv_x, piv_y, bp.contact_frame + 1, hitstop_ms);
        std::fclose(lf);
    }

    if (!opt || opt->write_preview_html) {
        write_vfx_preview_html(out_dir + "/" + bp.id + "_preview.html", bp, img_name);
        if (opt && opt->single_preview) {
            write_vfx_preview_html(out_dir + "/preview.html", bp, img_name);
        }
    }

    std::printf("[VFX-CPP] %s | %dx%d grid (%d frames, %dpx) | style=%s blend=%s outline=%s | edge=%d empty=%d -> %s\n",
                bp.id.c_str(), bp.cols, bp.rows, bp.frames, bp.cell,
                style_str, blend_str, bp.outline ? "on" : "off",
                edge_frames, empty_frames, img_path.c_str());
    return 0;
}

VfxBlueprint parse_blueprint(const JVal* j) {
    VfxBlueprint bp;
    bp.id = j_str(j_obj_get(j, "name"), j_str(j_obj_get(j, "id"), "fx_custom"));
    bp.display_zh = j_str(j_obj_get(j, "display_zh"), bp.id.c_str());
    bp.cell = static_cast<int>(j_num(j_obj_get(j, "cell"), j_num(j_obj_get(j, "size"), 64.0)));
    bp.frames = static_cast<int>(j_num(j_obj_get(j, "frames"), 12.0));
    bp.cols = static_cast<int>(j_num(j_obj_get(j, "cols"), 0.0));
    bp.rows = static_cast<int>(j_num(j_obj_get(j, "rows"), 0.0));
    if (const JVal* grid = j_obj_get(j, "grid")) {
        if (grid->type == J_STR) {
            int gc = 0, gr = 0;
            if (ff_vfx_parse_grid(grid->u.str, &gc, &gr) == 0) {
                bp.cols = gc;
                bp.rows = gr;
            }
        }
    }
    bp.fps = static_cast<int>(j_num(j_obj_get(j, "fps"), 16.0));
    bp.loop = j_bool(j_obj_get(j, "loop"), 0) != 0;
    bp.style = parse_style_str(j_str(j_obj_get(j, "style"), nullptr), FF_VFX_STYLE_SMOOTH);
    bp.outline = j_bool(j_obj_get(j, "outline"), 0) != 0;
    bp.blend = parse_blend_str(j_str(j_obj_get(j, "blend"), nullptr), FF_VFX_BLEND_ADD);
    bp.contact_frame = static_cast<int>(j_num(j_obj_get(j, "contact_frame"), -1.0));
    bp.contact_authored = bp.contact_frame >= 0;
    bp.seed = static_cast<uint32_t>(j_num(j_obj_get(j, "seed"), 1337.0));
    bp.angle_deg = static_cast<float>(j_num(j_obj_get(j, "angle_deg"), 0.0));
    if (const char* mp = j_str(j_obj_get(j, "mask"), nullptr)) bp.mask_path = mp;
    if (const char* kp = j_str(j_obj_get(j, "kind"), nullptr)) bp.kind = kp;
    if (const JVal* piv = j_obj_get(j, "pivot")) {
        if (j_arr_len(piv) >= 2) {
            bp.pivot.x = static_cast<float>(j_num(j_arr_get(piv, 0), 0.5));
            bp.pivot.y = static_cast<float>(j_num(j_arr_get(piv, 1), 0.5));
        }
    }

    const JVal* layers = j_obj_get(j, "vfx_layers");
    if (!layers) layers = j_obj_get(j, "layers");
    int nl = j_arr_len(layers);
    for (int i = 0; i < nl; ++i) {
        const JVal* jl = j_arr_get(layers, i);
        if (!jl || jl->type != J_OBJ) continue;
        VfxLayer L;
        L.type = parse_layer_type(j_str(j_obj_get(jl, "type"), "glow"));
        L.additive = parse_blend_str(j_str(j_obj_get(jl, "blend"), nullptr), bp.blend) == FF_VFX_BLEND_ADD;
        L.t_start = static_cast<float>(j_num(j_obj_get(jl, "t_start"), 0.0));
        L.t_end = static_cast<float>(j_num(j_obj_get(jl, "t_end"), 1.0));
        L.fade_in = static_cast<float>(j_num(j_obj_get(jl, "fade_in"), 0.12));
        L.fade_out = static_cast<float>(j_num(j_obj_get(jl, "fade_out"), 0.25));
        if (const JVal* off = j_obj_get(jl, "offset")) {
            if (j_arr_len(off) >= 2) {
                L.offset.x = static_cast<float>(j_num(j_arr_get(off, 0), 0.0));
                L.offset.y = static_cast<float>(j_num(j_arr_get(off, 1), 0.0));
            }
        }
        L.scale = static_cast<float>(j_num(j_obj_get(jl, "scale"), 1.0));
        L.tilt = static_cast<float>(j_num(j_obj_get(jl, "tilt"), 1.0));
        L.angle_deg = static_cast<float>(j_num(j_obj_get(jl, "angle_deg"), 0.0));
        L.r0 = static_cast<float>(j_num(j_obj_get(jl, "r0"), 0.18));
        L.r1 = static_cast<float>(j_num(j_obj_get(jl, "r1"), 0.72));
        L.width = static_cast<float>(j_num(j_obj_get(jl, "width"), 0.16));
        L.arc_start_deg = static_cast<float>(j_num(j_obj_get(jl, "arc_start_deg"), -140.0));
        L.arc_end_deg = static_cast<float>(j_num(j_obj_get(jl, "arc_end_deg"), 110.0));
        L.arc_span_deg = static_cast<float>(j_num(j_obj_get(jl, "arc_span_deg"), 130.0));
        L.spin = static_cast<float>(j_num(j_obj_get(jl, "spin"), 1.0));
        L.erosion = static_cast<float>(j_num(j_obj_get(jl, "erosion"), 0.35));
        L.noise_scale = static_cast<float>(j_num(j_obj_get(jl, "noise_scale"), 5.0));
        L.noise_speed = static_cast<float>(j_num(j_obj_get(jl, "noise_speed"), 2.0));
        L.intensity = static_cast<float>(j_num(j_obj_get(jl, "intensity"), 1.25));
        L.speed = static_cast<float>(j_num(j_obj_get(jl, "speed"), 0.85));
        L.gravity = static_cast<float>(j_num(j_obj_get(jl, "gravity"), 0.0));
        L.count = static_cast<int>(j_num(j_obj_get(jl, "count"), 14.0));
        L.sides = static_cast<int>(j_num(j_obj_get(jl, "sides"), 6.0));
        L.seed = static_cast<uint32_t>(j_num(j_obj_get(jl, "seed"), 1337.0 + i * 97.0));

        Vec3 main_c{0.35f, 0.88f, 1.0f};
        parse_hex_rgb(j_str(j_obj_get(jl, "color"), nullptr), main_c);
        L.color = main_c;
        L.core_color = derive_core_color(main_c);
        L.edge_color = derive_edge_color(main_c);
        parse_hex_rgb(j_str(j_obj_get(jl, "core_color"), nullptr), L.core_color);
        parse_hex_rgb(j_str(j_obj_get(jl, "edge_color"), nullptr), L.edge_color);
        bp.layers.push_back(L);
    }
    return bp;
}

VfxBlueprint make_preset(const char* kind, bool& ok) {
    ok = true;
    VfxBlueprint bp;
    bp.kind = kind ? kind : "glow";
    bp.id = std::string("fx_") + bp.kind;
    bp.cell = 64;
    bp.frames = 12;
    bp.fps = 16;
    bp.style = FF_VFX_STYLE_SMOOTH;
    bp.blend = FF_VFX_BLEND_ADD;
    bp.outline = false;

    auto set_col = [](VfxLayer& L, const char* hex) {
        parse_hex_rgb(hex, L.color);
        L.core_color = derive_core_color(L.color);
        L.edge_color = derive_edge_color(L.color);
    };

    if (!std::strcmp(kind, "slash")) {
        bp.display_zh = "月牙斩击";
        bp.loop = false;
        bp.contact_frame = 3;
        VfxLayer trail;
        trail.type = LayerType::ArcSlash;
        trail.r0 = 0.42f; trail.r1 = 0.66f; trail.width = 0.24f;
        trail.arc_start_deg = -145.0f; trail.arc_end_deg = 115.0f; trail.arc_span_deg = 155.0f;
        trail.erosion = 0.38f; trail.intensity = 1.15f;
        set_col(trail, "#38e8c6");
        bp.layers.push_back(trail);

        VfxLayer blade = trail;
        blade.width = 0.09f; blade.r1 = 0.70f; blade.arc_span_deg = 110.0f;
        blade.erosion = 0.18f; blade.intensity = 1.45f; blade.t_end = 0.85f;
        set_col(blade, "#a8fff0");
        bp.layers.push_back(blade);

        VfxLayer sparks;
        sparks.type = LayerType::Sparks;
        sparks.r0 = 0.35f; sparks.r1 = 0.86f; sparks.width = 0.14f; sparks.count = 14;
        sparks.t_start = 0.15f; sparks.intensity = 1.1f;
        set_col(sparks, "#7bf7ff");
        bp.layers.push_back(sparks);
    } else if (!std::strcmp(kind, "flame") || !std::strcmp(kind, "burn")) {
        bp.display_zh = !std::strcmp(kind, "burn") ? "灼烧烈焰" : "火焰升腾";
        bp.loop = true;
        bp.fps = 12;
        bp.pivot = {0.5f, 0.72f};
        VfxLayer f1;
        f1.type = LayerType::Flame;
        f1.width = 0.28f; f1.noise_scale = 4.6f; f1.noise_speed = 1.8f; f1.erosion = 0.32f; f1.intensity = 1.35f;
        set_col(f1, !std::strcmp(kind, "burn") ? "#ff5a1f" : "#ff8c24");
        bp.layers.push_back(f1);

        VfxLayer g;
        g.type = LayerType::Glow;
        g.offset = {0.0f, 0.15f}; g.r0 = 0.28f; g.r1 = 0.34f; g.intensity = 0.75f;
        set_col(g, "#ffd166");
        bp.layers.push_back(g);
    } else if (!std::strcmp(kind, "poison")) {
        bp.display_zh = "剧毒瘴气";
        bp.loop = true;
        bp.fps = 12;
        VfxLayer f1;
        f1.type = LayerType::Flame;
        f1.width = 0.32f; f1.noise_scale = 5.4f; f1.noise_speed = 1.4f; f1.erosion = 0.36f; f1.intensity = 1.25f;
        set_col(f1, "#6ee73b");
        bp.layers.push_back(f1);

        VfxLayer sp;
        sp.type = LayerType::Sparks;
        sp.r0 = 0.12f; sp.r1 = 0.72f; sp.width = 0.11f; sp.count = 10; sp.gravity = -0.35f; sp.intensity = 0.9f;
        set_col(sp, "#b9ff66");
        bp.layers.push_back(sp);
    } else if (!std::strcmp(kind, "vortex")) {
        bp.display_zh = "能量旋涡";
        bp.loop = true;
        bp.fps = 14;
        VfxLayer v;
        v.type = LayerType::Vortex;
        v.r0 = 0.14f; v.r1 = 0.84f; v.sides = 4; v.spin = 1.0f; v.noise_scale = 4.5f; v.intensity = 1.35f;
        set_col(v, "#52f0c8");
        bp.layers.push_back(v);

        VfxLayer r;
        r.type = LayerType::Ring;
        r.r0 = 0.55f; r.r1 = 0.65f; r.width = 0.14f; r.erosion = 0.25f; r.intensity = 0.65f;
        set_col(r, "#8ef7ff");
        bp.layers.push_back(r);
    } else if (!std::strcmp(kind, "rune_ring")) {
        bp.display_zh = "魔法法阵";
        bp.loop = true;
        bp.fps = 12;
        VfxLayer rn;
        rn.type = LayerType::Rune;
        rn.r0 = 0.52f; rn.r1 = 0.76f; rn.width = 0.12f; rn.tilt = 0.58f; rn.sides = 6; rn.count = 6; rn.intensity = 1.35f;
        set_col(rn, "#c084fc");
        bp.layers.push_back(rn);
    } else if (!std::strcmp(kind, "sigil") || !std::strcmp(kind, "pentagram")) {
        bp.display_zh = "五芒星大阵";
        bp.loop = true;
        bp.fps = 12;
        VfxLayer rn;
        rn.type = LayerType::Rune;
        rn.r0 = 0.72f; rn.r1 = 0.84f; rn.width = 0.065f; rn.tilt = 1.0f; rn.sides = 5; rn.count = 5; rn.intensity = 1.42f;
        set_col(rn, "#4dff9e");
        bp.layers.push_back(rn);
    } else if (!std::strcmp(kind, "beam_shaft")) {
        bp.display_zh = "垂直光柱(拆层)";
        bp.loop = false;
        bp.fps = 18;
        bp.contact_frame = 2;
        VfxLayer bm;
        bm.type = LayerType::Beam;
        bm.r1 = 0.94f; bm.width = 0.16f; bm.noise_scale = 3.2f; bm.noise_speed = 1.6f; bm.intensity = 1.48f;
        set_col(bm, "#92ffc4");
        bp.layers.push_back(bm);
    } else if (!std::strcmp(kind, "impact_ring")) {
        bp.display_zh = "地面冲击圈(拆层)";
        bp.loop = false;
        bp.fps = 18;
        bp.contact_frame = 1;
        VfxLayer r1;
        r1.type = LayerType::Ring;
        r1.r0 = 0.16f; r1.r1 = 0.84f; r1.width = 0.09f; r1.tilt = 1.0f; r1.erosion = 0.25f; r1.intensity = 1.38f;
        set_col(r1, "#6bffb4");
        bp.layers.push_back(r1);
        VfxLayer g;
        g.type = LayerType::Glow;
        g.r0 = 0.08f; g.r1 = 0.42f; g.t_end = 0.55f; g.intensity = 1.15f;
        set_col(g, "#d8ffe8");
        bp.layers.push_back(g);
    } else if (!std::strcmp(kind, "bolt")) {
        bp.display_zh = "落雷闪电";
        bp.loop = false;
        bp.fps = 18;
        bp.contact_frame = 2;
        VfxLayer b;
        b.type = LayerType::Bolt;
        b.r1 = 0.82f; b.width = 0.16f; b.count = 9; b.intensity = 1.45f;
        set_col(b, "#7dd3fc");
        bp.layers.push_back(b);

        VfxLayer g;
        g.type = LayerType::Glow;
        g.offset = {0.0f, 0.55f}; g.r0 = 0.18f; g.r1 = 0.45f; g.t_end = 0.65f; g.intensity = 1.1f;
        set_col(g, "#bae6fd");
        bp.layers.push_back(g);
    } else if (!std::strcmp(kind, "shockwave")) {
        bp.display_zh = "冲击波环";
        bp.loop = false;
        bp.contact_frame = 2;
        VfxLayer r1;
        r1.type = LayerType::Ring;
        r1.r0 = 0.12f; r1.r1 = 0.84f; r1.width = 0.18f; r1.tilt = 0.62f; r1.erosion = 0.42f; r1.intensity = 1.45f;
        set_col(r1, "#fbbf24");
        bp.layers.push_back(r1);

        VfxLayer g;
        g.type = LayerType::Glow;
        g.r0 = 0.12f; g.r1 = 0.48f; g.t_end = 0.45f; g.intensity = 1.25f;
        set_col(g, "#fef08a");
        bp.layers.push_back(g);
    } else if (!std::strcmp(kind, "nova")) {
        bp.display_zh = "新星爆发";
        bp.loop = false;
        bp.contact_frame = 3;
        VfxLayer flash;
        flash.type = LayerType::Glow;
        flash.r0 = 0.16f; flash.r1 = 0.65f; flash.t_end = 0.55f; flash.intensity = 1.5f;
        set_col(flash, "#f472b6");
        bp.layers.push_back(flash);

        VfxLayer ring;
        ring.type = LayerType::Ring;
        ring.r0 = 0.10f; ring.r1 = 0.86f; ring.width = 0.22f; ring.erosion = 0.45f; ring.intensity = 1.35f;
        set_col(ring, "#c084fc");
        bp.layers.push_back(ring);

        VfxLayer sp;
        sp.type = LayerType::Sparks;
        sp.r0 = 0.12f; sp.r1 = 0.90f; sp.width = 0.16f; sp.count = 20; sp.intensity = 1.3f;
        set_col(sp, "#fbcfe8");
        bp.layers.push_back(sp);
    } else if (!std::strcmp(kind, "beam")) {
        bp.display_zh = "圣光光柱";
        bp.loop = false;
        bp.contact_frame = 3;
        VfxLayer bm;
        bm.type = LayerType::Beam;
        bm.r1 = 0.88f; bm.width = 0.22f; bm.noise_scale = 5.0f; bm.intensity = 1.45f;
        set_col(bm, "#fcd34d");
        bp.layers.push_back(bm);

        VfxLayer ring;
        ring.type = LayerType::Ring;
        ring.offset = {0.0f, 0.55f}; ring.tilt = 0.45f; ring.r0 = 0.12f; ring.r1 = 0.72f; ring.width = 0.16f; ring.intensity = 1.2f;
        set_col(ring, "#fef08a");
        bp.layers.push_back(ring);
    } else if (!std::strcmp(kind, "hit_spark")) {
        bp.display_zh = "受击火花";
        bp.loop = false;
        bp.frames = 8;
        bp.fps = 20;
        bp.contact_frame = 1;
        VfxLayer g;
        g.type = LayerType::Glow;
        g.r0 = 0.10f; g.r1 = 0.42f; g.t_end = 0.5f; g.intensity = 1.55f;
        set_col(g, "#fff3b0");
        bp.layers.push_back(g);

        VfxLayer sp;
        sp.type = LayerType::Sparks;
        sp.r0 = 0.08f; sp.r1 = 0.84f; sp.width = 0.18f; sp.count = 16; sp.intensity = 1.4f;
        set_col(sp, "#ff9f1c");
        bp.layers.push_back(sp);
    } else {
        ok = false;
    }
    return bp;
}

} // namespace ff_vfx

extern "C" {

int ff_vfx_parse_grid(const char* grid_str, int* out_cols, int* out_rows) {
    if (!grid_str || !out_cols || !out_rows) return -1;
    int c = 0, r = 0;
    if (std::sscanf(grid_str, "%dx%d", &c, &r) != 2 &&
        std::sscanf(grid_str, "%dX%d", &c, &r) != 2) {
        return -1;
    }
    if (c < 1 || c > 32 || r < 1 || r > 32) return -1;
    *out_cols = c;
    *out_rows = r;
    return 0;
}

int ff_vfx_is_blueprint(const JVal* bp) {
    if (!bp || bp->type != J_OBJ) return 0;
    const char* cat = j_str(j_obj_get(bp, "category"), "");
    if (std::strcmp(cat, "vfx") == 0) return 1;
    if (j_obj_get(bp, "vfx_layers") != nullptr) return 1;
    if (j_obj_get(bp, "layers") != nullptr && j_obj_get(bp, "parts") == nullptr) return 1;
    return 0;
}

int ff_vfx_build_blueprint(const JVal* bp, const FFVfxOptions* opt) {
    if (!bp) return 1;
    const JVal* frames_value = j_obj_get(bp, "frames");
    const JVal* contact_value = j_obj_get(bp, "contact_frame");
    const double frames = j_num(frames_value, 12.0);
    const double contact = j_num(contact_value, -1.0);
    if ((frames_value && frames_value->type != J_NUM) ||
        !(frames >= 1 && frames <= 64 && frames == std::floor(frames))) {
        std::fprintf(stderr, "ERROR: VFX source frames must be an integer in 1–64\n");
        return 1;
    }
    if ((contact_value && contact_value->type != J_NUM) ||
        !(contact >= -1 && contact < frames && contact == std::floor(contact))) {
        std::fprintf(stderr, "ERROR: VFX contact_frame must be -1 (auto) or a valid zero-based frame in the source clip (%d frames)\n",
                     static_cast<int>(frames));
        return 1;
    }
    ff_vfx::VfxBlueprint parsed = ff_vfx::parse_blueprint(bp);
    if (parsed.layers.empty()) {
        std::fprintf(stderr, "ERROR: VFX blueprint '%s' has no layers\n", parsed.id.c_str());
        return 1;
    }
    return ff_vfx::execute_vfx_build(parsed, opt);
}

int ff_vfx_build_preset(const char* kind, const FFVfxOptions* opt) {
    bool ok = false;
    ff_vfx::VfxBlueprint bp = ff_vfx::make_preset(kind, ok);
    if (!ok) {
        std::fprintf(stderr, "ERROR: Unknown fx kind '%s' (expected slash|flame|burn|vortex|poison|rune_ring|bolt|shockwave|nova|beam|hit_spark)\n",
                     kind ? kind : "");
        return 1;
    }
    return ff_vfx::execute_vfx_build(bp, opt);
}

} // extern "C"
