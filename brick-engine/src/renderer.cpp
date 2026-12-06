#include "renderer.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <thread>

#include "raycast.h"

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kSelfOffset = 1e-3f; // 2.5 mm, avoids re-hitting the surface we start on
constexpr float kFar = 1e30f;
constexpr float kSunCone = 0.035f;   // angular radius of the sun in radians: controls shadow softness

// Lighting setup: late-afternoon sun from the south-east, blue sky, warm sunlight.
const Vec3 kSunDir = normalize(Vec3{0.45f, 0.62f, 0.35f}); // towards the sun, about 38 degrees up
const Vec3 kSunColor{3.2f, 2.8f, 2.2f};                    // sun irradiance (warm)
const Vec3 kZenith{0.20f, 0.40f, 0.85f};
const Vec3 kHorizon{0.75f, 0.84f, 0.95f};
const Vec3 kSkyAverage{0.55f, 0.62f, 0.75f};               // rough average sky radiance

Vec3 albedo_of(uint8_t m) {
    switch (m) {
        case Grass:        return {0.20f, 0.42f, 0.10f};
        case Dirt:         return {0.30f, 0.19f, 0.10f};
        case Sand:         return {0.75f, 0.65f, 0.42f};
        case Stone:        return {0.42f, 0.41f, 0.43f};
        case Water:        return {0.05f, 0.22f, 0.36f};
        case Wood:         return {0.40f, 0.26f, 0.13f};
        case Leaves:       return {0.10f, 0.34f, 0.08f};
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
        case TractorRed:   return {0.62f, 0.05f, 0.04f};
        case Tire:         return {0.03f, 0.03f, 0.03f};
        case Rim:          return {0.85f, 0.62f, 0.08f};
        case Headlight:    return {1.00f, 0.95f, 0.70f};
        case Brick:        return {0.55f, 0.22f, 0.15f};
        default:           return {1.00f, 0.00f, 1.00f}; // magenta = unknown material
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
Vec3 sun_direction_sample(Rng& rng) {
    Vec3 t, b;
    onb(kSunDir, t, b);
    const float r = kSunCone * std::sqrt(rng.next());
    const float phi = 2.0f * kPi * rng.next();
    return normalize(kSunDir + t * (r * std::cos(phi)) + b * (r * std::sin(phi)));
}

// Sky radiance seen in direction d: gradient, bright sun disc and a soft glow around it.
Vec3 sky(Vec3 d) {
    const float up = std::clamp(d.y, 0.0f, 1.0f);
    Vec3 c = kHorizon * (1.0f - std::sqrt(up)) + kZenith * std::sqrt(up);
    const float s = std::max(0.0f, dot(d, kSunDir));
    c = c + kSunColor * (std::pow(s, 2000.0f) * 40.0f) + Vec3{1.0f, 0.9f, 0.7f} * (std::pow(s, 12.0f) * 0.25f);
    return c;
}

// Direct sun on a diffuse surface (Lambert with 1/pi), with one soft-shadow ray.
Vec3 sun_term(const World& w, Vec3 p, Vec3 n, Rng& rng) {
    const Vec3 l = sun_direction_sample(rng);
    const float ndl = dot(n, l);
    if (ndl <= 0.0f) return {};
    if (cast_ray(w, Ray{p, l}, kFar).hit) return {};
    return kSunColor * (ndl / kPi);
}

// One light path: camera ray, direct sun, and one diffuse bounce.
// The bounce ray either sees the sky or hits a surface that is lit by the sun.
// Over many samples this gives soft shadows, colour bleeding and sky light.
Vec3 trace_path(const World& w, const Ray& ray, const RenderSettings& s, Rng& rng) {
    const Hit hit = cast_ray(w, ray, kFar);
    if (!hit.hit) return sky(ray.dir);
    if (length(hit.normal) == 0.0f) return {}; // started inside a brick

    const Vec3 n = hit.normal;
    const Vec3 p = ray.origin + ray.dir * hit.t + n * kSelfOffset;
    const Vec3 albedo = albedo_of(hit.material);

    const Vec3 direct = sun_term(w, p, n, rng);

    const Vec3 d = cosine_hemisphere(n, rng);
    const Hit bounce = cast_ray(w, Ray{p, d}, kFar);
    Vec3 incoming;
    if (!bounce.hit) {
        incoming = sky(d);
    } else if (length(bounce.normal) > 0.0f) {
        const Vec3 n2 = bounce.normal;
        const Vec3 p2 = p + d * bounce.t + n2 * kSelfOffset;
        incoming = mul(albedo_of(bounce.material), sun_term(w, p2, n2, rng) + kSkyAverage * 0.5f);
    }

    const Vec3 lit = mul(albedo, direct + incoming);

    // Atmospheric haze: distant surfaces fade towards the horizon colour.
    const float fog = 1.0f - std::exp(-s.fog_density * hit.t);
    return lit * (1.0f - fog) + kHorizon * fog;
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
    const size_t count = size_t(acc.width) * size_t(acc.height);
    rgb.resize(count * 3);
    const float inv = acc.samples > 0 ? 1.0f / float(acc.samples) : 0.0f;
    for (size_t i = 0; i < count * 3; ++i) {
        const float c = aces(acc.sum[i] * inv * s.exposure);
        rgb[i] = to_byte(c);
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
