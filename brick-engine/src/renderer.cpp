#include "renderer.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <thread>

#include "raycast.h"
#include "wind.h"

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kSelfOffset = 1e-3f; // 2.5 mm, avoids re-hitting the surface we start on
constexpr float kFar = 1e30f;
const Vec3 kHeadlightColor{1.0f, 0.95f, 0.75f};

// Terrain beyond the farm. The farm footprint is 1024 x 1024 centred at (512, 512).
constexpr float kFarmCentre = 512.0f;
constexpr float kFlatUntil = 760.0f;   // distance from the centre where hills start to rise
constexpr float kHillsFull = 1400.0f;  // distance where hills reach full height

Vec3 albedo_of(uint8_t m) {
    switch (m) {
        case Grass:        return {0.20f, 0.42f, 0.10f};
        case Dirt:         return {0.30f, 0.19f, 0.10f};
        case Sand:         return {0.75f, 0.65f, 0.42f};
        case Stone:        return {0.42f, 0.41f, 0.43f};
        case Water:        return {0.05f, 0.22f, 0.36f};
        case Wood:         return {0.40f, 0.26f, 0.13f};
        case Leaves:       return {0.12f, 0.36f, 0.09f};
        case BarnRed:      return {0.48f, 0.10f, 0.08f};
        case Roof:         return {0.22f, 0.20f, 0.21f};
        case Plank:        return {0.82f, 0.82f, 0.78f};
        case Glass:        return {0.08f, 0.14f, 0.22f};
        case Metal:        return {0.45f, 0.47f, 0.50f};
        case Hay:          return {0.78f, 0.60f, 0.20f};
        case Wheat:        return {0.70f, 0.58f, 0.22f};
        case FlowerPink:   return {0.90f, 0.35f, 0.55f};
        case FlowerYellow: return {0.95f, 0.78f, 0.15f};
        case FlowerWhite:  return {0.92f, 0.92f, 0.88f};
        case TractorPaint: return {0.04f, 0.19f, 0.05f};  // deep tractor green
        case Tire:         return {0.03f, 0.03f, 0.03f};
        case Rim:          return {0.42f, 0.03f, 0.02f};  // red rims
        case Headlight:    return {1.00f, 0.95f, 0.70f};
        case Brick:        return {0.55f, 0.22f, 0.15f};
        case TallGrass:    return {0.30f, 0.56f, 0.16f};
        case PineLeaves:   return {0.05f, 0.20f, 0.10f};
        // Ripe bread wheat: golden straw and ears, paler awns, dry tan leaves.
        case WheatStem:    return {0.68f, 0.56f, 0.28f};
        case WheatEar:     return {0.74f, 0.55f, 0.24f};
        case WheatAwn:     return {0.82f, 0.68f, 0.38f};
        case WheatLeaf:    return {0.56f, 0.48f, 0.25f};
        case Chassis:      return {0.055f, 0.057f, 0.062f};
        case BlackTrim:    return {0.018f, 0.018f, 0.02f};
        // Barn house.
        case Flint:        return {0.50f, 0.47f, 0.40f};   // lime mortar; the stones are in albedo_at
        case CharredWood:  return {0.028f, 0.025f, 0.022f};
        case RoofMetal:    return {0.035f, 0.037f, 0.040f};
        case ClearGlass:   return {0.0f, 0.0f, 0.0f};
        case Plaster:      return {0.80f, 0.78f, 0.74f};
        case Oak:          return {0.48f, 0.33f, 0.18f};
        case Fabric:       return {0.30f, 0.30f, 0.29f};
        case FabricLight:  return {0.82f, 0.80f, 0.76f};
        case FabricAccent: return {0.55f, 0.33f, 0.08f};
        case Rug:          return {0.55f, 0.15f, 0.10f};
        case KitchenUnit:  return {0.10f, 0.16f, 0.14f};
        case Worktop:      return {0.75f, 0.74f, 0.72f};
        case Ceramic:      return {0.85f, 0.85f, 0.83f};
        case LampGlow:     return {1.00f, 0.85f, 0.60f};
        case LampShade:    return {0.85f, 0.78f, 0.65f};
        case FireGlow:     return {1.00f, 0.45f, 0.12f};
        case Books:        return {0.40f, 0.30f, 0.25f};
        // Ripe, dry field corn: straw-coloured stalks and husks, grey-brown leaves.
        case CornStalk:    return {0.60f, 0.50f, 0.32f};
        case CornLeaf:     return {0.52f, 0.43f, 0.28f};
        case CornHusk:     return {0.80f, 0.70f, 0.48f};
        case CornTassel:   return {0.45f, 0.34f, 0.20f};
        case CornGrain:    return {0.92f, 0.62f, 0.10f};
        case BinSteel:     return {0.60f, 0.62f, 0.64f};
        case Concrete:     return {0.58f, 0.57f, 0.53f};
        case Gravel:       return {0.48f, 0.45f, 0.40f};
        case CombineGreen: return {0.05f, 0.24f, 0.06f};
        case CombineYellow: return {0.85f, 0.62f, 0.04f};
        case Skin:         return {0.56f, 0.36f, 0.26f};
        case Denim:        return {0.07f, 0.11f, 0.22f};
        case Shirt:        return {0.55f, 0.12f, 0.10f};
        case Hair:         return {0.10f, 0.065f, 0.04f};
        case EyeWhite:     return {0.80f, 0.78f, 0.74f};
        case Iris:         return {0.22f, 0.34f, 0.42f};
        case Lips:         return {0.58f, 0.31f, 0.28f};
        case Leather:      return {0.15f, 0.08f, 0.035f};
        case Stitch:       return {0.60f, 0.45f, 0.24f};
        case Canvas:       return {0.13f, 0.16f, 0.085f};
        case PlantLeaf:    return {0.09f, 0.20f, 0.05f};
        case LeafVein:     return {0.38f, 0.45f, 0.30f};
        case PlantStem:    return {0.17f, 0.34f, 0.08f};
        case PumpkinRind:  return {0.80f, 0.33f, 0.04f};
        case PumpkinStem:  return {0.40f, 0.36f, 0.20f};
        case Strawberry:   return {0.62f, 0.03f, 0.04f};
        case StrawberryPale: return {0.75f, 0.78f, 0.52f};
        case Achene:       return {0.80f, 0.62f, 0.18f};
        case StrawberryLeaf: return {0.06f, 0.17f, 0.045f};
        case Cucumber:     return {0.10f, 0.25f, 0.08f};
        case CucumberPale: return {0.42f, 0.52f, 0.24f};
        case TrellisNet:   return {0.85f, 0.85f, 0.80f};
        case Straw:        return {0.58f, 0.48f, 0.27f};
        case ScytheSteel:  return {0.13f, 0.14f, 0.16f};
        case ScytheEdge:   return {0.82f, 0.82f, 0.84f};
        case AshWood:      return {0.52f, 0.38f, 0.22f};
        case Stubble:      return {0.30f, 0.40f, 0.12f};
        case Swath:        return {0.36f, 0.48f, 0.15f};
        case CutGrass:     return {0.20f, 0.40f, 0.08f};
        default:          return {1.00f, 0.00f, 1.00f}; // magenta = unknown material
    }
}

uint64_t splitmix(uint64_t x) {
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

// xorshift64* generator, one per pixel sample so threads never share state.
struct Rng {
    uint64_t s;
    uint32_t next_u32() {
        s ^= s >> 12;
        s ^= s << 25;
        s ^= s >> 27;
        return uint32_t((s * 0x2545F4914F6CDD1Dull) >> 32);
    }
    float next() { return float(next_u32() >> 8) * (1.0f / 16777216.0f); } // [0, 1)
};

// Orthonormal basis (t, b) around the unit vector n.
void onb(Vec3 n, Vec3& t, Vec3& b) {
    const Vec3 up = std::abs(n.y) < 0.99f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
    t = normalize(cross(up, n));
    b = cross(n, t);
}

// Cosine-weighted direction in the hemisphere around n (pdf = cos / pi).
Vec3 cosine_hemisphere(Vec3 n, Rng& rng) {
    const float u1 = rng.next();
    const float u2 = rng.next();
    const float r = std::sqrt(u1);
    const float phi = 2.0f * kPi * u2;
    Vec3 t, b;
    onb(n, t, b);
    return normalize(t * (r * std::cos(phi)) + b * (r * std::sin(phi)) + n * std::sqrt(std::max(0.0f, 1.0f - u1)));
}

// Random direction inside the sun's cone. Averaging these gives soft penumbras.
Vec3 sun_direction_sample(const Lighting& L, Rng& rng) {
    Vec3 t, b;
    onb(L.sun_dir, t, b);
    const float r = L.sun_cone * std::sqrt(rng.next());
    const float phi = 2.0f * kPi * rng.next();
    return normalize(L.sun_dir + t * (r * std::cos(phi)) + b * (r * std::sin(phi)));
}

// ---- Noise, used for colour variation, water ripples and clouds ----

uint32_t hash3(int x, int y, int z) {
    uint32_t h = uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u ^ uint32_t(z) * 83492791u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}

float hash01(int x, int y, int z) { return float(hash3(x, y, z) & 0xffffffu) * (1.0f / 16777216.0f); }

// Smooth 2D value noise in [0, 1].
float value_noise(float x, float z) {
    const float fx = std::floor(x), fz = std::floor(z);
    const int ix = int(fx), iz = int(fz);
    float tx = x - fx, tz = z - fz;
    tx = tx * tx * (3.0f - 2.0f * tx);
    tz = tz * tz * (3.0f - 2.0f * tz);
    const float a = hash01(ix, 0, iz), b = hash01(ix + 1, 0, iz);
    const float c = hash01(ix, 0, iz + 1), d = hash01(ix + 1, 0, iz + 1);
    const float ab = a + (b - a) * tx, cd = c + (d - c) * tx;
    return ab + (cd - ab) * tz;
}

// Fractal noise: several octaves of value noise, in [0, 1].
float fbm(float x, float z, int octaves) {
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * value_noise(x, z);
        norm += amp;
        x = x * 2.03f + 17.1f;
        z = z * 2.03f - 9.7f;
        amp *= 0.5f;
    }
    return sum / norm;
}

// Sky radiance seen in direction d: gradient, clouds, bright sun disc and a soft glow.
// sun_disc = false for diffuse bounces: the sun is already counted by the shadow ray,
// and hitting its tiny, very bright disc by chance would only add bright speckles.
Vec3 sky(Vec3 d, const RenderSettings& s, bool sun_disc = true) {
    const float up = std::clamp(d.y, 0.0f, 1.0f);
    const Lighting& L = s.lighting;
    Vec3 c = L.horizon * (1.0f - std::sqrt(up)) + L.zenith * std::sqrt(up);

    // Clouds: fractal noise projected on a layer high above, so they shrink towards the horizon.
    // Their colour comes from the sky and the sun, so they turn warm at golden hour.
    float cloud_alpha = 0.0f;
    if (d.y > 0.02f) {
        const float u = d.x / d.y * 0.9f, v = d.z / d.y * 0.9f;
        const float n = fbm(u + 3.0f, v - 7.0f, 5);
        float cover = std::clamp((n - 0.52f) / 0.2f, 0.0f, 1.0f);
        cover = cover * cover * (3.0f - 2.0f * cover);
        const float horizon_fade = std::clamp((d.y - 0.02f) / 0.15f, 0.0f, 1.0f);
        cloud_alpha = cover * horizon_fade * 0.95f;
        const float thick = std::clamp((n - 0.52f) / 0.35f, 0.0f, 1.0f);
        const Vec3 cloud = (L.horizon * 0.85f + L.sun_color * 0.16f) * (1.0f - 0.35f * thick);
        c = c * (1.0f - cloud_alpha) + cloud * cloud_alpha;
    }

    const float sd = std::max(0.0f, dot(d, L.sun_dir));
    const float disc = sun_disc ? std::pow(sd, 2000.0f) * 40.0f * (1.0f - cloud_alpha) : 0.0f; // sun disc, hidden by clouds
    const float glow = std::pow(sd, 12.0f) * 0.25f;                           // warm halo around it
    return c + L.sun_color * disc + Vec3{1.0f, 0.9f, 0.7f} * glow;
}

float smoothstep(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Colour of the brick that was hit, with variation so surfaces do not look flat:
// large patches (dry and lush grass, darker soil), a tint per tree, one shade per
// barn board or roof row, and a small random jitter per voxel.
Vec3 albedo_at(const Hit& h, const RenderSettings& s) {
    Vec3 a = albedo_of(h.material);
    const float r = hash01(h.x, h.y, h.z) - 0.5f;                 // per-voxel jitter, -0.5 .. 0.5
    const float r2 = hash01(h.x + 911, h.y - 37, h.z + 101) - 0.5f;
    switch (h.material) {
        case Grass:
        case TallGrass: {
            const float n = fbm(h.x * 0.025f, h.z * 0.025f, 3);
            const float dry = smoothstep(0.55f, 0.75f, n) * 0.6f;
            const float lush = (1.0f - smoothstep(0.25f, 0.45f, n)) * 0.25f;
            a = a * (1.0f - dry) + Vec3{0.40f, 0.40f, 0.14f} * dry;
            a = a * (1.0f - lush);
            if (h.material == TallGrass && h.y >= 2) a = a * 1.15f; // lighter tips
            // A gust flattens the grass and shows the lighter side of the blades: waves of
            // lighter colour travel across the meadow.
            if (s.wind_strength > 0.0f) {
                const float g = wind_gust(float(h.x), float(h.z), s.wind_time) * std::min(1.0f, s.wind_strength);
                a = a * (1.0f + 0.25f * g) + Vec3{0.04f, 0.03f, 0.0f} * g;
            }
            a = Vec3{a.x * (1.0f + r * 0.30f), a.y * (1.0f + r * 0.25f + r2 * 0.10f), a.z * (1.0f + r * 0.30f)};
            break;
        }
        case Leaves:
        case PineLeaves: {
            const float tint = fbm(h.x * 0.04f + 50.0f, h.z * 0.04f, 2);
            a = Vec3{a.x * (0.8f + 0.5f * tint), a.y * (0.9f + 0.2f * tint), a.z * (1.1f - 0.3f * tint)};
            a = a * (1.0f + r * 0.45f);
            break;
        }
        case Dirt:
            a = a * ((0.8f + 0.4f * fbm(h.x * 0.05f, h.z * 0.05f, 2)) * (1.0f + r * 0.30f));
            break;
        case Wheat:
            a = h.y >= 5 ? Vec3{0.86f, 0.68f, 0.26f} : Vec3{0.55f, 0.52f, 0.20f}; // golden ears, greener stalks
            a = a * (1.0f + r * 0.25f);
            break;
        case WheatStem:
        case WheatEar:
        case WheatAwn:
        case WheatLeaf: {
            // Parts of the field ripen later and stay a little green; each micro-voxel
            // gets its own small jitter. In a gust the bent plants look lighter.
            const float green = smoothstep(0.55f, 0.8f, fbm(h.x * 0.03f + 17.0f, h.z * 0.03f, 3)) * 0.45f;
            a = a * (1.0f - green) + Vec3{0.46f, 0.50f, 0.22f} * green;
            const float rm = hash01(h.x * 8 + h.micro % 8, h.y * 8 + (h.micro / 8) % 8, h.z * 8 + h.micro / 64) - 0.5f;
            a = a * (1.0f + rm * 0.22f + r * 0.08f);
            if (s.wind_strength > 0.0f)
                a = a * (1.0f + 0.15f * wind_gust(float(h.x), float(h.z), s.wind_time) * std::min(1.0f, s.wind_strength));
            break;
        }
        case BarnRed:
            a = a * (1.0f + (hash01((h.x + h.z) / 2, 7, 3) - 0.5f) * 0.25f + r * 0.06f); // vertical boards
            break;
        case Roof:
            a = a * (1.0f + (hash01(h.y, 11, (h.x + h.z) / 4) - 0.5f) * 0.35f + r * 0.10f); // shingle rows
            break;
        // Barn house: h.x, h.y, h.z are micro-voxels (8 per brick) of the house model.
        case Flint: {
            // Knapped flint nodules in courses, set in pale lime mortar.
            const int row = h.y >> 2;
            const int u = h.x + h.z + row * 3;
            const int cell = u >= 0 ? u / 5 : (u - 4) / 5;
            if ((h.y & 3) == 0 || u - cell * 5 == 0) {
                a = a * (1.0f + r * 0.15f);
            } else {
                const float k = hash01(cell, row, 5);
                const float shade = 0.05f + 0.11f * k;
                a = k > 0.85f ? Vec3{0.42f, 0.40f, 0.36f} : Vec3{shade, shade * 1.02f, shade * 1.08f};
                a = a * (1.0f + r * 0.2f);
            }
            break;
        }
        case CharredWood: {
            // Vertical boards, each a little different, with the cracked charred surface.
            const int board = ((h.x + h.z) >> 3);
            const bool gap = ((h.x + h.z) & 7) == 0;
            a = a * ((gap ? 0.55f : 1.0f) * (1.0f + (hash01(board, 3, 9) - 0.5f) * 0.5f + r * 0.35f));
            break;
        }
        case RoofMetal:
            a = a * ((h.z & 31) < 2 ? 1.8f : 1.0f + r * 0.05f);   // standing seams
            break;
        case Oak: {
            // Boards 1.5 bricks wide with staggered joints and grain.
            const int board = h.x / 12;
            const bool joint = ((h.z + board * 37) % 96) == 0 || h.x % 12 == 0;
            const float tone = 0.8f + 0.4f * hash01(board, (h.z + board * 37) / 96, 2);
            const float grain = 0.92f + 0.08f * std::sin(float(h.x) * 2.1f + float(h.z) * 0.13f);
            a = a * (tone * grain * (joint ? 0.7f : 1.0f) + r * 0.05f);
            break;
        }
        case Rug: {
            // Kilim-like diamonds in cream on a rust ground.
            const int dx = std::abs(((h.x % 24) + 24) % 24 - 12), dz = std::abs(((h.z % 24) + 24) % 24 - 12);
            const int d = dx + dz;
            if (d == 8 || d == 9) a = Vec3{0.80f, 0.74f, 0.60f};
            else if (d < 3) a = Vec3{0.12f, 0.16f, 0.22f};
            a = a * (1.0f + r * 0.2f);
            break;
        }
        case Books: {
            static const Vec3 kSpines[6] = {{0.45f, 0.10f, 0.08f}, {0.10f, 0.18f, 0.35f}, {0.70f, 0.62f, 0.45f},
                                            {0.15f, 0.30f, 0.18f}, {0.80f, 0.78f, 0.72f}, {0.25f, 0.20f, 0.18f}};
            a = kSpines[hash3(h.z / 3, h.y / 20, h.x / 40) % 6] * (1.0f + r * 0.1f);
            break;
        }
        case Fabric:
        case FabricLight:
        case FabricAccent:
            a = a * (1.0f + r * 0.08f + 0.05f * float((h.x + h.y + h.z) & 1));
            break;
        case CornStalk:
        case CornLeaf:
        case CornHusk:
        case CornTassel: {
            // Some plants have dried more than others; each micro-voxel gets a small jitter.
            const float dry = fbm(h.x * 0.05f + 31.0f, h.z * 0.05f, 2);
            a = a * (0.8f + 0.4f * dry);
            if (h.material == CornLeaf) a = mul(a, Vec3{1.0f, 0.97f - 0.12f * dry, 0.92f - 0.2f * dry});
            const float rm = hash01(h.x * 8 + h.micro % 8, h.y * 8 + (h.micro / 8) % 8, h.z * 8 + h.micro / 64) - 0.5f;
            a = a * (1.0f + rm * 0.3f);
            break;
        }
        case CornGrain:
            a = a * (1.0f + r * 0.35f);
            break;
        case BinSteel: {
            // Corrugated sheets: bright and dark bands every 7.6 cm (the ripples catch the light),
            // and sheets of slightly different shine.
            const float ripple = 0.5f + 0.5f * std::sin(float(h.y) * (2.0f * kPi / 5.0f));
            a = a * (0.82f + 0.3f * ripple + (hash01(h.x / 96, h.y / 72, h.z / 96) - 0.5f) * 0.12f + r * 0.03f);
            break;
        }
        case Gravel:
            a = a * (1.0f + r * 0.25f + r2 * 0.1f);
            break;
        case Concrete:
            a = a * (1.0f + r * 0.08f + (fbm(h.x * 0.1f, h.z * 0.1f, 2) - 0.5f) * 0.2f);
            break;
        case Wood:  a = a * (1.0f + r * 0.25f); break;
        case Shirt: {
            // Flannel plaid: dark bands across and along, black where they cross, a thin pale
            // line through each square. Micro-voxel coordinates of the part the ray hit.
            const int u = (((h.x + h.z) % 20) + 20) % 20, v = ((h.y % 20) + 20) % 20;
            const bool bu = u < 7, bv = v < 7;
            if (bu && bv) a = Vec3{0.07f, 0.05f, 0.07f};
            else if (bu || bv) a = a * 0.45f + Vec3{0.03f, 0.03f, 0.06f};
            else if (u == 13 || v == 13) a = Vec3{0.62f, 0.55f, 0.42f};
            a = a * (1.0f + r * 0.08f);
            break;
        }
        case Denim: {
            // Diagonal twill and a slightly worn, uneven blue.
            const bool twill = (((h.x + h.y + h.z) % 3) + 3) % 3 == 0;
            a = a * ((twill ? 0.85f : 1.0f) * (1.0f + (hash01(h.x / 24, h.y / 24, h.z / 24) - 0.5f) * 0.2f) + r * 0.05f);
            break;
        }
        case Skin: a = a * (1.0f + r * 0.04f + (hash01(h.x / 6, h.y / 6, h.z / 6) - 0.5f) * 0.03f); break;
        case Hair: a = a * (1.0f + r * 0.5f); break;
        case PlantLeaf:
        case StrawberryLeaf:
            // Leaves differ a little from one another, and are mottled within.
            a = a * (1.0f + r * 0.12f + (hash01(h.x / 40, h.y / 40, h.z / 40) - 0.5f) * 0.3f);
            break;
        case PumpkinRind: a = a * (1.0f + r * 0.06f + (hash01(h.x / 16, h.y / 16, h.z / 16) - 0.5f) * 0.15f); break;
        case Stone: a = a * (1.0f + r * 0.35f); break;
        case Hay:   a = a * (1.0f + r * 0.20f); break;
        case Straw: a = a * (1.0f + r * 0.3f + r2 * 0.2f); break;
        case CutGrass: {
            // Fresh blades, some already wilting to a duller yellow-green in the sun.
            const float wilt = hash01(h.x, h.z, 77) * 0.3f;
            a = a * (1.0f - wilt) + Vec3{0.42f, 0.44f, 0.16f} * wilt;
            a = a * (1.0f + r * 0.25f);
            break;
        }
        case AshWood: {
            // Ash: long grain lines and a slightly polished, darker patina where the hands hold it.
            const float grain = 0.88f + 0.12f * std::sin(float(h.x + h.z) * 1.7f + 3.0f * hash01(h.y / 16, 5, 9));
            a = a * (grain + r * 0.08f);
            break;
        }
        case ScytheSteel:
            // Hammer-peened, blued steel: small patches of slightly different shade.
            a = a * (1.0f + (hash01(h.x / 2, h.y, h.z / 2) - 0.5f) * 0.25f);
            break;
        case Sand:  a = a * (1.0f + r * 0.12f); break;
        default:    a = a * (1.0f + r * 0.06f); break;
    }
    return a;
}

// Glossy coat on top of the diffuse colour: f0 is the reflectance seen head-on.
// Metals tint their reflection with their own colour.
struct Gloss {
    float f0;
    float roughness;
    bool metallic;
};

Gloss gloss_of(uint8_t m) {
    switch (m) {
        case Water:        return {0.02f, 0.03f, false};
        case Glass:        return {0.04f, 0.00f, false};
        case TractorPaint: return {0.05f, 0.06f, false};
        case Chassis:      return {0.04f, 0.30f, false};
        case BlackTrim:    return {0.04f, 0.15f, false};
        case Rim:          return {0.05f, 0.15f, false};
        case Metal:        return {0.55f, 0.25f, true};
        case BinSteel:     return {0.30f, 0.30f, true};
        case CombineGreen: return {0.05f, 0.08f, false};
        case CombineYellow: return {0.05f, 0.10f, false};
        case Oak:          return {0.04f, 0.25f, false};
        case Ceramic:      return {0.05f, 0.05f, false};
        case Worktop:      return {0.04f, 0.10f, false};
        case KitchenUnit:  return {0.04f, 0.20f, false};
        case RoofMetal:    return {0.04f, 0.45f, false};
        case ClearGlass:   return {0.04f, 0.00f, false};
        case EyeWhite:     return {0.04f, 0.02f, false};
        case Iris:         return {0.04f, 0.02f, false};
        case Skin:         return {0.03f, 0.40f, false};
        case Leather:      return {0.04f, 0.30f, false};
        case ScytheSteel:  return {0.50f, 0.16f, true};
        case ScytheEdge:   return {0.92f, 0.03f, true};
        case AshWood:      return {0.04f, 0.28f, false};
        case Lips:         return {0.03f, 0.25f, false};
        case Strawberry:   return {0.05f, 0.06f, false};
        case StrawberryPale: return {0.04f, 0.10f, false};
        case Cucumber:     return {0.04f, 0.18f, false};
        case PumpkinRind:  return {0.04f, 0.22f, false};
        case PlantLeaf:    return {0.03f, 0.35f, false};
        case StrawberryLeaf: return {0.04f, 0.20f, false};
        default:          return {0.00f, 0.00f, false};
    }
}

// Small ripples on the water: the surface normal follows the slope of a noise field.
Vec3 water_normal(Vec3 p) {
    const float k = 0.6f, e = 0.3f;
    const float h0 = fbm(p.x * k, p.z * k, 2);
    const float hx = fbm((p.x + e) * k, p.z * k, 2);
    const float hz = fbm(p.x * k, (p.z + e) * k, 2);
    return normalize(Vec3{-(hx - h0) / e * 0.6f, 1.0f, -(hz - h0) / e * 0.6f});
}

// Height of the terrain beyond the farm. Flat (height 1, the top of the ground layer)
// near the farm, rising into hills further away.
float terrain_height(float x, float z) {
    const float dx = x - kFarmCentre, dz = z - kFarmCentre;
    const float r = std::sqrt(dx * dx + dz * dz);
    const float w = smoothstep(kFlatUntil, kHillsFull, r);
    if (w <= 0.0f) return 1.0f;
    const float h = 0.5f + 0.5f * std::sin(x * 0.0024f + 1.3f) * std::cos(z * 0.0019f - 0.4f)
                  + 0.25f * std::sin(x * 0.0068f + z * 0.0044f);
    return 1.0f + 420.0f * w * std::max(0.0f, h - 0.1f);
}

// Sphere-traces the heightfield. Returns the first distance where the ray is below it.
bool terrain_hit(Vec3 o, Vec3 d, float max_t, float& t_out) {
    float t = 0.0f;
    for (int i = 0; i < 400 && t < max_t; ++i) {
        const Vec3 p = o + d * t;
        const float dy = p.y - terrain_height(p.x, p.z);
        if (dy < 0.05f) {
            t_out = t;
            return true;
        }
        t += std::max(dy * 0.3f, 1.5f);
    }
    return false;
}

// Radiance of a ray that did not hit any brick: terrain on the horizon, otherwise the sky.
Vec3 miss_radiance(Vec3 origin, Vec3 dir, const RenderSettings& s, bool sun_disc = true) {
    float t = 0.0f;
    if (!terrain_hit(origin, dir, 16000.0f, t)) return sky(dir, s, sun_disc);

    const Vec3 p = origin + dir * t;
    const float e = 1.0f;
    const float dhdx = (terrain_height(p.x + e, p.z) - terrain_height(p.x - e, p.z)) / (2.0f * e);
    const float dhdz = (terrain_height(p.x, p.z + e) - terrain_height(p.x, p.z - e)) / (2.0f * e);
    const Vec3 n = normalize(Vec3{-dhdx, 1.0f, -dhdz});
    const float h = terrain_height(p.x, p.z);
    const float forest = std::clamp(smoothstep(100.0f, 220.0f, h) + (fbm(p.x * 0.01f, p.z * 0.01f, 3) - 0.5f), 0.0f, 1.0f);
    const Vec3 albedo = Vec3{0.18f, 0.34f, 0.12f} * (1.0f - forest) + Vec3{0.07f, 0.17f, 0.08f} * forest;

    const Lighting& L = s.lighting;
    const float ndl = std::max(0.0f, dot(n, L.sun_dir));
    const Vec3 lit = L.sun_color * (ndl / kPi) + L.sky_average * 0.5f;
    const float fog = 1.0f - std::exp(-s.fog_density * t);
    return mul(albedo, lit) * (1.0f - fog) + L.horizon * fog;
}

// Direct sun on a diffuse surface (Lambert with 1/pi), with one soft-shadow ray.
Vec3 sun_term(const World& w, Vec3 p, Vec3 n, Rng& rng, const RenderSettings& s) {
    const Vec3 l = sun_direction_sample(s.lighting, rng);
    const float ndl = dot(n, l);
    if (ndl <= 0.0f) return {};
    // Sunlight goes through windows (losing a little) and past lamp shades.
    const Hit h = cast_ray(w, Ray{p, l, uint8_t(kPassGlass | kPassLamps)}, kFar);
    if (h.hit) return {};
    return s.lighting.sun_color * (ndl / kPi * (h.crossed_glass ? 0.85f : 1.0f));
}

// Light from a spot light (headlight) with inverse-square falloff and a shadow ray.
Vec3 spot_term(const World& w, Vec3 p, Vec3 n, const SpotLight& light) {
    const Vec3 to = light.position - p;
    const float dist2 = dot(to, to);
    const float dist = std::sqrt(dist2);
    if (dist < 1e-4f) return {};
    const Vec3 dir = to * (1.0f / dist);          // from the surface towards the light
    const float ndl = dot(n, dir);
    if (ndl <= 0.0f) return {};
    if (dist > light.range) return {};
    float cone = 1.0f;
    if (light.cos_cone > -1.0f) {
        const float cosang = dot(-dir, light.direction);
        if (cosang < light.cos_cone) return {};
        cone = std::clamp((cosang - light.cos_cone) / 0.08f, 0.0f, 1.0f);
    }
    if (cast_ray(w, Ray{p, dir, light.pass}, dist - 0.5f).hit) return {};
    return light.intensity * (ndl * cone / ((dist2 + 1.0f) * kPi));
}

// Light given off by a surface itself: headlights, lamp bulbs and shades, the stove fire.
bool emission(uint8_t m, const RenderSettings& s, Vec3& out) {
    switch (m) {
        case Headlight:
            if (s.headlight_emission <= 0.0f) return false;
            out = kHeadlightColor * s.headlight_emission;
            return true;
        case LampGlow:
            if (s.lamp_emission <= 0.0f) return false;
            out = Vec3{1.0f, 0.82f, 0.55f} * (s.lamp_emission * 6.0f);
            return true;
        case LampShade:
            if (s.lamp_emission <= 0.0f) return false;
            out = Vec3{1.0f, 0.78f, 0.50f} * (s.lamp_emission * 1.6f);
            return true;
        case FireGlow:
            out = Vec3{1.0f, 0.42f, 0.10f} * 5.0f;
            return true;
        default:
            return false;
    }
}

// Light arriving along a reflected ray: sky, terrain, or a surface lit by the sun.
Vec3 reflected_radiance(const World& w, Vec3 p, Vec3 dir, const RenderSettings& s, Rng& rng) {
    const Hit h = cast_ray(w, Ray{p, dir, kPassGlass}, kFar);
    if (!h.hit) return miss_radiance(p, dir, s);
    if (length(h.normal) == 0.0f) return {};
    Vec3 e;
    if (emission(h.material, s, e)) return e;
    const Vec3 p2 = p + dir * h.t + h.normal * kSelfOffset;
    return mul(albedo_at(h, s), sun_term(w, p2, h.normal, rng, s) + s.lighting.sky_average * 0.5f);
}

// One light path: camera ray, direct light (sun and headlights) and one diffuse bounce.
// The bounce ray sees the sky or terrain, or hits a surface lit by the sun.
// Over many samples this gives soft shadows, colour bleeding and sky light.
Vec3 trace_path(const World& w, const Ray& ray, const RenderSettings& s, Rng& rng) {
    const Hit hit = cast_ray(w, ray, kFar);
    if (!hit.hit) return miss_radiance(ray.origin, ray.dir, s);
    if (length(hit.normal) == 0.0f) return {}; // started inside a brick

    const float fog = 1.0f - std::exp(-s.fog_density * hit.t);
    const auto haze = [&](Vec3 c) { return c * (1.0f - fog) + s.lighting.horizon * fog; };

    Vec3 glow;
    if (emission(hit.material, s, glow)) return haze(glow);

    const Vec3 n = hit.normal;

    // Window glass: a faint reflection, and the rest goes on through to what is behind it.
    if (hit.material == ClearGlass) {
        const float cosi = std::max(0.0f, -dot(ray.dir, n));
        const float F = 0.04f + 0.96f * std::pow(1.0f - cosi, 5.0f);
        const Vec3 behind = trace_path(w, Ray{ray.origin + ray.dir * hit.t, ray.dir, kPassGlass}, s, rng);
        const Vec3 r = ray.dir - n * (2.0f * dot(ray.dir, n));
        const Vec3 refl = reflected_radiance(w, ray.origin + ray.dir * hit.t + n * kSelfOffset, r, s, rng);
        return haze(behind * ((1.0f - F) * 0.9f) + refl * F);
    }

    const Vec3 p = ray.origin + ray.dir * hit.t + n * kSelfOffset;
    const Vec3 albedo = albedo_at(hit, s);

    Vec3 direct = sun_term(w, p, n, rng, s);
    for (const SpotLight& light : s.spot_lights) direct = direct + spot_term(w, p, n, light);

    const Vec3 d = cosine_hemisphere(n, rng);
    const Hit bounce = cast_ray(w, Ray{p, d, kPassGlass}, kFar);
    Vec3 incoming;
    if (!bounce.hit) {
        incoming = miss_radiance(p, d, s, false);
    } else if (bounce.material == FireGlow || bounce.material == Headlight) {
        emission(bounce.material, s, incoming);
    } else if (bounce.material == LampGlow || bounce.material == LampShade) {
        // The lamps already shine through their point lights; counting them again here would
        // only add bright speckles.
    } else if (length(bounce.normal) > 0.0f) {
        const Vec3 n2 = bounce.normal;
        const Vec3 p2 = p + d * bounce.t + n2 * kSelfOffset;
        incoming = mul(albedo_at(bounce, s), sun_term(w, p2, n2, rng, s) + s.lighting.sky_average * 0.5f);
    }

    Vec3 color = mul(albedo, direct + incoming);

    // Glossy coat: mix in a reflection, more of it at grazing angles (Schlick's Fresnel).
    const Gloss g = gloss_of(hit.material);
    if (g.f0 > 0.0f) {
        const Vec3 ns = (hit.material == Water && n.y > 0.5f) ? water_normal(p) : n;
        const float cosi = std::max(0.0f, dot(-ray.dir, ns));
        const float F = g.f0 + (1.0f - g.f0) * std::pow(1.0f - cosi, 5.0f);
        Vec3 r = ray.dir - ns * (2.0f * dot(ray.dir, ns));
        if (g.roughness > 0.0f)
            r = normalize(r + Vec3{rng.next() * 2.0f - 1.0f, rng.next() * 2.0f - 1.0f, rng.next() * 2.0f - 1.0f} * g.roughness);
        if (dot(r, n) <= 0.0f) r = ray.dir - n * (2.0f * dot(ray.dir, n)); // keep it above the face
        const Vec3 refl = reflected_radiance(w, p, r, s, rng);
        color = color * (1.0f - F) + (g.metallic ? mul(refl, albedo) : refl) * F;
    }

    return haze(color);
}

// Filmic tone curve (Narkowicz' ACES fit), applied per channel.
float aces(float x) {
    return std::clamp((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f), 0.0f, 1.0f);
}

uint8_t to_byte(float c) {
    c = std::pow(std::clamp(c, 0.0f, 1.0f), 1.0f / 2.2f); // sRGB-like gamma
    return uint8_t(c * 255.0f + 0.5f);
}

} // namespace

Lighting lighting_for(TimeOfDay t) {
    Lighting L;
    switch (t) {
        case TimeOfDay::Day:
            // Late-afternoon sun about 38 degrees up, from the south-east. Blue sky.
            L.sun_dir = normalize(Vec3{0.45f, 0.62f, 0.35f});
            // Strong sun against a dimmer sky gives contrast: bright lit faces, blue shade.
            L.sun_color = Vec3{4.6f, 4.0f, 3.2f};
            L.sun_cone = 0.009f;
            L.zenith = Vec3{0.14f, 0.32f, 0.78f};
            L.horizon = Vec3{0.62f, 0.74f, 0.90f};
            L.sky_average = Vec3{0.30f, 0.38f, 0.55f};
            break;
        case TimeOfDay::GoldenHour:
            // Summer afternoon, sun about 30 degrees up in the west-south-west.
            // Warm, low light and long, clean shadows.
            L.sun_dir = normalize(Vec3{-0.66f, 0.50f, 0.56f});
            L.sun_color = Vec3{5.0f, 3.2f, 1.5f};
            L.sun_cone = 0.009f;
            L.zenith = Vec3{0.30f, 0.52f, 0.92f};
            L.horizon = Vec3{1.00f, 0.74f, 0.48f};
            L.sky_average = Vec3{0.34f, 0.38f, 0.48f};
            break;
        case TimeOfDay::Dusk:
            // The dusk look used so far: dim sun, low light, dark sky.
            L.sun_dir = normalize(Vec3{0.45f, 0.62f, 0.35f});
            L.sun_color = Vec3{0.32f, 0.28f, 0.22f};
            L.sun_cone = 0.035f;
            L.zenith = Vec3{0.20f, 0.40f, 0.85f} * 0.22f;
            L.horizon = Vec3{0.75f, 0.84f, 0.95f} * 0.22f;
            L.sky_average = Vec3{0.55f, 0.62f, 0.75f} * 0.22f;
            break;
    }
    return L;
}

Lighting lighting_at(float hour, float* exposure) {
    hour = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
    // Summer in Romania: sunrise about 5:30, sunset about 20:30, the sun up to about 62 degrees.
    constexpr float kRise = 5.5f, kSet = 20.5f;
    const float deg = kPi / 180.0f;
    float elev, az;
    if (hour >= kRise && hour <= kSet) {
        const float k = (hour - kRise) / (kSet - kRise);
        elev = 62.0f * std::sin(kPi * k);
        az = kPi * k;                                   // east (+x) .. south (+z) .. west (-x)
    } else {
        const float since = hour > kSet ? hour - kSet : hour + 24.0f - kSet; // 0 .. 9 hours
        elev = -20.0f * std::sin(kPi * since / (24.0f - (kSet - kRise)));
        az = kPi + kPi * since / 9.0f;
    }
    const auto keyed = [&](float e, const Vec3 (&v)[4]) {
        // Key elevations: night -12, dusk -3, golden 8, day 25 degrees.
        static const float key[4] = {-12.0f, -3.0f, 8.0f, 25.0f};
        if (e <= key[0]) return v[0];
        for (int i = 1; i < 4; ++i)
            if (e <= key[i]) {
                const float t = (e - key[i - 1]) / (key[i] - key[i - 1]);
                return v[i - 1] * (1.0f - t) + v[i] * t;
            }
        return v[3];
    };
    static const Vec3 zenith[4] = {{0.003f, 0.005f, 0.014f}, {0.044f, 0.088f, 0.187f}, {0.30f, 0.52f, 0.92f}, {0.14f, 0.32f, 0.78f}};
    static const Vec3 horizon[4] = {{0.012f, 0.016f, 0.030f}, {0.30f, 0.20f, 0.16f}, {1.00f, 0.74f, 0.48f}, {0.62f, 0.74f, 0.90f}};
    static const Vec3 average[4] = {{0.006f, 0.008f, 0.016f}, {0.11f, 0.12f, 0.16f}, {0.34f, 0.38f, 0.48f}, {0.30f, 0.38f, 0.55f}};
    static const Vec3 sun[4] = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {5.0f, 3.2f, 1.5f}, {4.6f, 4.0f, 3.2f}};

    Lighting L;
    L.zenith = keyed(elev, zenith);
    L.horizon = keyed(elev, horizon);
    L.sky_average = keyed(elev, average);
    const float e = std::max(elev, 0.5f) * deg;
    L.sun_dir = normalize(Vec3{std::cos(az) * std::cos(e), std::sin(e), std::sin(az) * std::cos(e)});
    L.sun_color = keyed(elev, sun) * smoothstep(-1.0f, 4.0f, elev);
    L.sun_cone = 0.009f;
    if (elev < -2.0f) {
        // The moon, high in the south-west, lights the night a little (and casts soft shadows).
        L.sun_dir = normalize(Vec3{-0.35f, 0.62f, 0.70f});
        L.sun_color = Vec3{0.050f, 0.058f, 0.080f} * smoothstep(-2.0f, -9.0f, elev);
        L.sun_cone = 0.006f;
    }
    if (exposure) *exposure = 1.0f + 2.2f * smoothstep(2.0f, -12.0f, elev);
    return L;
}

void accumulate(const World& world, const Camera& cam, const RenderSettings& s, Accumulator& acc, int spp) {
    if (acc.width != s.width || acc.height != s.height) acc.reset(s.width, s.height);
    const int W = acc.width;
    const int H = acc.height;

    const Vec3 forward = normalize(cam.target - cam.position);
    const Vec3 right = normalize(cross(forward, Vec3{0.0f, 1.0f, 0.0f}));
    const Vec3 up = cross(right, forward);
    const float tan_half = std::tan(cam.fov_deg * kPi / 360.0f);
    const float aspect = float(W) / float(H);
    const uint64_t first = uint64_t(acc.samples);

    // Rows are handed out to threads through an atomic counter.
    std::atomic<int> next_row{0};
    auto worker = [&] {
        for (int y = next_row.fetch_add(1); y < H; y = next_row.fetch_add(1)) {
            for (int x = 0; x < W; ++x) {
                const size_t pixel = size_t(y) * size_t(W) + size_t(x);
                float* out = &acc.sum[pixel * 3];
                for (int k = 0; k < spp; ++k) {
                    Rng rng{splitmix(uint64_t(pixel) * 1000003ull + (first + uint64_t(k)) * 7919ull + 1ull) | 1ull};

                    // Jittered sub-pixel position gives anti-aliasing.
                    const float fx = float(x) + rng.next();
                    const float fy = float(y) + rng.next();
                    const float u = (2.0f * fx / float(W) - 1.0f) * aspect * tan_half;
                    const float v = (1.0f - 2.0f * fy / float(H)) * tan_half;
                    const Ray ray{cam.position, normalize(forward + right * u + up * v)};

                    const Vec3 c = trace_path(world, ray, s, rng);
                    out[0] += c.x;
                    out[1] += c.y;
                    out[2] += c.z;
                }
            }
        }
    };

    const unsigned n_threads = s.threads > 0 ? unsigned(s.threads)
                                             : std::max(1u, std::thread::hardware_concurrency());
    std::vector<std::thread> pool;
    pool.reserve(n_threads);
    for (unsigned i = 0; i < n_threads; ++i) pool.emplace_back(worker);
    for (auto& t : pool) t.join();

    acc.samples += spp;
}

void resolve(const Accumulator& acc, const RenderSettings& s, std::vector<uint8_t>& rgb) {
    const int W = acc.width, H = acc.height;
    rgb.resize(size_t(W) * size_t(H) * 3);
    const float inv = acc.samples > 0 ? 1.0f / float(acc.samples) : 0.0f;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const size_t i = (size_t(y) * size_t(W) + size_t(x)) * 3;
            Vec3 c{acc.sum[i], acc.sum[i + 1], acc.sum[i + 2]};
            c = c * (inv * s.exposure);

            // A little more colour: push channels away from the luminance.
            const float lum = 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z;
            c = Vec3{lum, lum, lum} + (c - Vec3{lum, lum, lum}) * 1.12f;

            // Gentle vignette, like a real lens: corners are slightly darker.
            const float dx = (x + 0.5f) / float(W) - 0.5f, dy = (y + 0.5f) / float(H) - 0.5f;
            c = c * (1.0f - 0.55f * (dx * dx + dy * dy));

            rgb[i + 0] = to_byte(aces(std::max(0.0f, c.x)));
            rgb[i + 1] = to_byte(aces(std::max(0.0f, c.y)));
            rgb[i + 2] = to_byte(aces(std::max(0.0f, c.z)));
        }
}

std::vector<uint8_t> render(const World& world, const Camera& camera, const RenderSettings& settings) {
    Accumulator acc;
    accumulate(world, camera, settings, acc, settings.spp);
    std::vector<uint8_t> rgb;
    resolve(acc, settings, rgb);
    return rgb;
}

bool write_ppm(const std::string& path, int width, int height, const std::vector<uint8_t>& rgb) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f << "P6\n" << width << " " << height << "\n255\n";
    f.write(reinterpret_cast<const char*>(rgb.data()), std::streamsize(rgb.size()));
    return bool(f);
}
