#include "renderer.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <thread>

#include "raycast.h"

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kSelfOffset = 1e-3f; // 2.5 mm, avoids re-hitting the surface we start on
constexpr float kFar = 1e30f;

const Vec3 kSunDir = normalize(Vec3{0.45f, 1.0f, 0.3f});
const Vec3 kSunColor{1.0f, 0.95f, 0.85f};
const Vec3 kSkyAmbient{0.35f, 0.40f, 0.50f};

Vec3 albedo_of(uint8_t material) {
    switch (material) {
        case Grass: return {0.30f, 0.60f, 0.20f};
        case Brick: return {0.70f, 0.25f, 0.18f};
        case Stone: return {0.50f, 0.50f, 0.52f};
        case Wood:  return {0.45f, 0.30f, 0.15f};
        case Sand:  return {0.85f, 0.75f, 0.50f};
        default:    return {1.0f, 0.0f, 1.0f}; // magenta = unknown material
    }
}

// Small xorshift32 RNG, one per pixel, so threads never share state.
struct Rng {
    uint32_t state;
    float next() { // [0, 1)
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return float(state >> 8) * (1.0f / 16777216.0f);
    }
};

// Cosine-weighted direction in the hemisphere around n.
Vec3 cosine_hemisphere(Vec3 n, Rng& rng) {
    const float u1 = rng.next();
    const float u2 = rng.next();
    const float r = std::sqrt(u1);
    const float phi = 2.0f * kPi * u2;
    const float lx = r * std::cos(phi);
    const float ly = r * std::sin(phi);
    const float lz = std::sqrt(std::max(0.0f, 1.0f - u1));

    // Build an orthonormal basis (tx, ty, n).
    const Vec3 up = std::abs(n.y) < 0.99f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 tx = normalize(cross(up, n));
    const Vec3 ty = cross(n, tx);
    return normalize(tx * lx + ty * ly + n * lz);
}

Vec3 sky(Vec3 dir) {
    const float t = 0.5f * (dir.y + 1.0f);
    return Vec3{1.0f, 1.0f, 1.0f} * (1.0f - t) + Vec3{0.45f, 0.65f, 0.95f} * t;
}

Vec3 shade_hit(const World& world, const Ray& ray, const Hit& hit, const RenderSettings& s, Rng& rng) {
    const Vec3 n = hit.normal;
    const Vec3 p = ray.origin + ray.dir * hit.t + n * kSelfOffset;

    // Direct sun light, with a shadow ray toward the sun.
    const float ndl = std::max(0.0f, dot(n, kSunDir));
    float sun = 0.0f;
    if (ndl > 0.0f && !cast_ray(world, Ray{p, kSunDir}, kFar).hit)
        sun = ndl;

    // Ambient occlusion: fraction of cosine-weighted rays that hit something nearby.
    float ao = 1.0f;
    if (s.ao_samples > 0) {
        int blocked = 0;
        for (int i = 0; i < s.ao_samples; ++i) {
            const Ray r{p, cosine_hemisphere(n, rng)};
            if (cast_ray(world, r, s.ao_radius).hit) ++blocked;
        }
        ao = 1.0f - s.ao_strength * float(blocked) / float(s.ao_samples);
    }

    const Vec3 light = kSkyAmbient * ao + kSunColor * sun;
    return mul(albedo_of(hit.material), light);
}

Vec3 trace_pixel(const World& world, const Ray& ray, const RenderSettings& s, Rng& rng) {
    const Hit hit = cast_ray(world, ray, kFar);
    if (!hit.hit) return sky(ray.dir);
    if (length(hit.normal) == 0.0f) return Vec3{0.0f, 0.0f, 0.0f}; // started inside a brick
    return shade_hit(world, ray, hit, s, rng);
}

uint8_t to_byte(float c) {
    c = std::clamp(c, 0.0f, 1.0f);
    c = std::pow(c, 1.0f / 2.2f); // gamma
    return uint8_t(c * 255.0f + 0.5f);
}

} // namespace

std::vector<uint8_t> render(const World& world, const Camera& cam, const RenderSettings& s) {
    const int W = s.width;
    const int H = s.height;
    std::vector<uint8_t> rgb(size_t(W) * size_t(H) * 3);

    const Vec3 forward = normalize(cam.target - cam.position);
    const Vec3 right = normalize(cross(forward, Vec3{0.0f, 1.0f, 0.0f}));
    const Vec3 up = cross(right, forward);
    const float tan_half = std::tan(cam.fov_deg * kPi / 360.0f);
    const float aspect = float(W) / float(H);

    // Rows are handed out to threads through an atomic counter.
    std::atomic<int> next_row{0};
    auto worker = [&] {
        for (int y = next_row.fetch_add(1); y < H; y = next_row.fetch_add(1)) {
            for (int x = 0; x < W; ++x) {
                // Primary ray through the pixel centre.
                const float u = (2.0f * (float(x) + 0.5f) / float(W) - 1.0f) * aspect * tan_half;
                const float v = (1.0f - 2.0f * (float(y) + 0.5f) / float(H)) * tan_half;
                const Ray ray{cam.position, normalize(forward + right * u + up * v)};

                Rng rng{((uint32_t(y) * uint32_t(W) + uint32_t(x)) * 2654435761u) | 1u};
                const Vec3 c = trace_pixel(world, ray, s, rng);

                const size_t i = (size_t(y) * size_t(W) + size_t(x)) * 3;
                rgb[i + 0] = to_byte(c.x);
                rgb[i + 1] = to_byte(c.y);
                rgb[i + 2] = to_byte(c.z);
            }
        }
    };

    const unsigned n_threads = s.threads > 0 ? unsigned(s.threads)
                                             : std::max(1u, std::thread::hardware_concurrency());
    std::vector<std::thread> pool;
    pool.reserve(n_threads);
    for (unsigned i = 0; i < n_threads; ++i) pool.emplace_back(worker);
    for (auto& t : pool) t.join();

    return rgb;
}

bool write_ppm(const std::string& path, int width, int height, const std::vector<uint8_t>& rgb) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f << "P6\n" << width << " " << height << "\n255\n";
    f.write(reinterpret_cast<const char*>(rgb.data()), std::streamsize(rgb.size()));
    return bool(f);
}
