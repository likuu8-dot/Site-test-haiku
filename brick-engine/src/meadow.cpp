#include "meadow.h"

#include <cmath>

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kStep = 1.0f / float(kMicro);
constexpr int kGrassX = 16, kGrassY = 3, kGrassZ = 16;

enum GrassPart { Blade = 0, DryBlade = 1, SeedHead = 2 };
enum FlowerPart { Stem = 0, Petal = 1, Centre = 2, FlowerBlade = 3 };

struct Rng {
    uint32_t s;
    float next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return float(s & 0xffffffu) / 16777216.0f;
    }
};

uint32_t hash3(int x, int y, int z) {
    uint32_t h = uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u ^ uint32_t(z) * 83492791u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}

// A blade of grass: one micro-voxel thick, it rises and bends over towards its tip.
void blade(TileBuilder& t, float x, float z, float h, float az, float bend, int part) {
    const Vec3 d{std::cos(az), 0.0f, std::sin(az)};
    Vec3 p{x, 0.0f, z};
    float pitch = 1.45f;
    for (float s = 0.0f; s < h; s += kStep * 0.8f) {
        t.put(p, part);
        p = p + (d * std::cos(pitch) + Vec3{0.0f, 1.0f, 0.0f} * std::sin(pitch)) * (kStep * 0.8f);
        pitch -= bend * kStep * 0.8f;
    }
}

} // namespace

Meadow::Meadow() {
    {
        TileBuilder t(kGrassX, kGrassY, kGrassZ);
        Rng r{12345u};
        for (int i = 0; i < 2600; ++i) {
            const float x = r.next() * float(kGrassX), z = r.next() * float(kGrassZ);
            const float h = 0.8f + 2.0f * r.next() * r.next() + 0.4f * r.next(); // 10-40 cm
            const int part = r.next() < 0.2f ? DryBlade : Blade;
            blade(t, x, z, h, r.next() * 2.0f * kPi, 0.25f + 0.5f * r.next(), part);
            // Some stems carry a seed head.
            if (r.next() < 0.08f) {
                const float hh = 1.6f + 0.8f * r.next();
                for (float y = 0.0f; y < hh; y += kStep * 0.8f) t.put(Vec3{x, y, z}, DryBlade);
                for (float y = hh; y < hh + 0.4f; y += kStep * 0.8f) t.disc(Vec3{x, y, z}, 0.05f, SeedHead);
            }
        }
        grass_ = t.finish();
    }
    {
        // Stubble: what a scythe leaves, cut 3-6 cm above the ground, with a few low leaves.
        TileBuilder t(kGrassX, 1, kGrassZ);
        Rng r{4242u};
        for (int i = 0; i < 2600; ++i) {
            const float x = r.next() * float(kGrassX), z = r.next() * float(kGrassZ);
            const float h = 0.25f + 0.25f * r.next();
            const int part = r.next() < 0.3f ? DryBlade : Blade;
            for (float y = 0.0f; y < h; y += kStep * 0.8f) t.put(Vec3{x + 0.1f * y * (r.next() - 0.5f), y, z}, part);
        }
        stubble_ = t.finish();
    }
    {
        // Swath: blades and stems lying across each other, more of them in the middle of the row.
        TileBuilder t(kGrassX, 1, kGrassZ);
        Rng r{9191u};
        for (int i = 0; i < 1800; ++i) {
            const float x = r.next() * float(kGrassX), z = r.next() * float(kGrassZ);
            const float len = 1.2f + 1.6f * r.next();               // 15-35 cm long blades
            const float a = 0.6f + (r.next() - 0.5f) * 1.4f;          // mostly lying the same way
            const Vec3 d{std::cos(a), 0.0f, std::sin(a)};
            float y = 0.05f + 0.55f * r.next() * r.next();
            const int part = r.next() < 0.35f ? DryBlade : r.next() < 0.05f ? SeedHead : Blade;
            Vec3 p{x, y, z};
            for (float s = 0.0f; s < len; s += kStep * 0.8f) {
                t.put(p, part);
                p = p + d * (kStep * 0.8f) + Vec3{0.0f, (r.next() - 0.5f) * 0.05f, 0.0f};
                p.y = std::min(0.95f, std::max(0.0f, p.y));
            }
        }
        swath_ = t.finish();
    }
    for (int v = 0; v < 4; ++v) {
        TileBuilder t(1, 1, 1);
        Rng r{uint32_t(777 + v * 31)};
        const float x = 0.4f + 0.2f * r.next(), z = 0.4f + 0.2f * r.next(), h = 0.6f + 0.25f * r.next();
        for (float y = 0.0f; y < h; y += kStep * 0.8f) t.put(Vec3{x + 0.05f * y, y, z}, Stem);
        const Vec3 head{x + 0.05f * h, h, z};
        const int petals = 5 + v;
        for (int k = 0; k < petals; ++k) {
            const float a = float(k) * 2.0f * kPi / float(petals) + r.next() * 0.3f;
            for (float s = 0.06f; s < 0.22f; s += kStep * 0.7f)
                t.put(head + Vec3{std::cos(a) * s, 0.02f - 0.15f * s * s, std::sin(a) * s}, Petal);
        }
        t.disc(head + Vec3{0.0f, 0.03f, 0.0f}, 0.06f, Centre);
        for (int i = 0; i < 6; ++i)
            blade(t, r.next(), r.next(), 0.5f + 0.4f * r.next(), r.next() * 2.0f * kPi, 0.6f + 0.6f * r.next(), FlowerBlade);
        flowers_[v] = t.finish();
    }
}

const DetailBlock* Meadow::block(uint8_t m, int x, int y, int z) const {
    const int tx = ((x % kGrassX) + kGrassX) % kGrassX, tz = ((z % kGrassZ) + kGrassZ) % kGrassZ;
    if (m == Stubble) return y == 1 ? stubble_.at(tx, 0, tz) : nullptr;
    if (m == Swath) return swath_.at(tx, 0, tz);
    if (m == TallGrass) {
        const int ly = std::min(std::max(y - 1, 0), kGrassY - 1);
        return grass_.at(((x % kGrassX) + kGrassX) % kGrassX, ly, ((z % kGrassZ) + kGrassZ) % kGrassZ);
    }
    return flowers_[hash3(x, y, z) & 3u].at(0, 0, 0);
}

uint8_t Meadow::part_material(uint8_t m, int part) const {
    if (m == Stubble) return part == Blade ? TallGrass : WheatLeaf;
    if (m == Swath) return part == Blade ? CutGrass : part == DryBlade ? TallGrass : WheatStem;
    if (m == TallGrass) return part == Blade ? TallGrass : part == DryBlade ? WheatLeaf : WheatStem;
    switch (part) {
        case Stem: return TallGrass;
        case Petal: return m;
        case Centre: return m == FlowerYellow ? Wood : FlowerYellow;
        default: return TallGrass;
    }
}
