#include "corn.h"

#include "tile.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kStep = 1.0f / float(kMicro);
constexpr int kRows = 8;                       // rows in the repeated block
constexpr float kRowSpacing = 6.0f;            // 75 cm
constexpr int kPerRow = 42;                    // plants per row in the block: 19 cm apart
constexpr float kPlantSpacing = float(CornField::kTileZ) / float(kPerRow);

enum Part { Stalk = 0, Leaf = 1, Husk = 2, Tassel = 3 };

struct Rng {
    uint32_t s;
    float next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return float(s & 0xffffffu) / 16777216.0f;
    }
};

uint32_t seed_of(int a, int b, uint32_t salt) {
    uint32_t h = uint32_t(a) * 0x9E3779B1u ^ uint32_t(b) * 0x85EBCA77u ^ salt * 0xC2B2AE3Du;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return h | 1u;
}


// A dry leaf: it leaves the stalk rising, arches over and hangs down. A ribbon of micro-voxels
// across its width, widest in the middle.
void leaf(TileBuilder& t, Vec3 start, float azimuth, float len, float width, float pitch0, float droop, int part) {
    const Vec3 d{std::cos(azimuth), 0.0f, std::sin(azimuth)};
    const Vec3 side{-std::sin(azimuth), 0.0f, std::cos(azimuth)};
    const Vec3 up{0.0f, 1.0f, 0.0f};
    Vec3 p = start;
    float pitch = pitch0;
    const float ds = kStep * 0.8f;
    for (float u = 0.0f; u < len; u += ds) {
        const float k = u / len;
        const float hw = 0.5f * width * std::min(1.0f, 0.35f + 1.6f * k) * std::sqrt(std::max(0.0f, 1.0f - k));
        // Dry leaves curl: the two halves fold up a little along the midrib.
        for (float s = -hw; s <= hw; s += kStep * 0.8f)
            t.put(p + side * s + up * (std::fabs(s) * 0.5f), part);
        t.put(p, part);
        p = p + (d * std::cos(pitch) + up * std::sin(pitch)) * ds;
        pitch = std::max(-1.45f, pitch - droop * ds);
    }
}

void plant(TileBuilder& t, float bx, float bz, Rng& r) {
    const Vec3 up{0.0f, 1.0f, 0.0f};
    const float H = 18.0f + 3.6f * r.next();                 // to the base of the tassel: 2.25-2.7 m
    const float lean_a = r.next() * 2.0f * kPi, lean = 0.15f + 0.45f * r.next();
    const Vec3 lean_v{std::cos(lean_a) * lean, 0.0f, std::sin(lean_a) * lean};
    const auto axis = [&](float y) {
        const float h = y / H;
        return Vec3{bx, y, bz} + lean_v * (h * h);
    };

    // Stalk: about 2.8 cm at the base, 1.5 cm at the top, a node every 20 cm.
    for (float y = 0.0f; y < H; y += kStep * 0.7f) {
        const float h = y / H;
        const float r0 = 0.11f - 0.05f * h;
        const bool node = std::fmod(y + 0.6f, 1.6f) < 0.12f && y > 1.0f;
        t.disc(axis(y), node ? r0 + 0.03f : r0, Stalk);
    }
    // Brace roots at the base.
    for (int i = 0; i < 5; ++i) {
        const float a = (float(i) + r.next()) * 2.0f * kPi / 5.0f;
        const Vec3 o{std::cos(a), 0.0f, std::sin(a)};
        t.rod(axis(0.7f), Vec3{bx, 0.0f, bz} + o * 0.45f, 0.03f, Stalk);
    }

    // Leaves: two ranks on opposite sides, alternating up the stalk. The lower ones are dead
    // and hang down; the upper ones are shorter and arch.
    const float rank = r.next() * kPi;
    const int n_leaves = 8 + int(r.next() * 3.0f);
    for (int i = 0; i < n_leaves; ++i) {
        const float hy = H * (0.12f + 0.72f * (float(i) + 0.3f * r.next()) / float(n_leaves));
        const float az = rank + float(i % 2) * kPi + (r.next() - 0.5f) * 0.7f;
        const float mid = 1.0f - std::fabs(float(i) - float(n_leaves) * 0.45f) / float(n_leaves);
        const float len = (4.4f + 2.6f * mid) * (0.85f + 0.3f * r.next());      // 55-90 cm
        const float width = 0.5f + 0.25f * mid;                                    // 6-9 cm
        const bool dead = i < 3 && r.next() < 0.7f;
        const float pitch0 = dead ? -0.2f - 0.6f * r.next() : 0.5f + 0.5f * r.next();
        const float droop = dead ? 0.5f : 0.35f + 0.35f * r.next();
        const Vec3 at = axis(hy) + Vec3{std::cos(az), 0.0f, std::sin(az)} * 0.1f;
        // The sheath wraps the stalk for a hand's width above the node.
        t.rod(axis(hy), axis(hy + 0.9f), 0.13f, Leaf);
        leaf(t, at + up * 0.8f, az, len, width * (dead ? 0.6f : 1.0f), pitch0, droop, Leaf);
    }

    // The ear in its husk, hanging from a short shank at about 1.1 m.
    if (r.next() < 0.96f) {
        const float ey = 8.0f + 1.6f * r.next();
        const float az = rank + kPi * 0.5f + (r.next() - 0.5f) * 0.8f;
        const Vec3 out{std::cos(az), 0.0f, std::sin(az)};
        const Vec3 base = axis(ey) + out * 0.12f;
        const Vec3 shank_end = base + out * 0.7f + up * 0.35f;
        t.rod(base, shank_end, 0.06f, Husk);
        // Ripe ears droop: from pointing up along the stalk to hanging down.
        const float hang = -0.4f - 0.9f * r.next();
        const Vec3 dir = normalize(out * std::cos(hang) + up * std::sin(hang));
        const float L = 1.6f + 0.3f * r.next(), R = 0.21f;
        for (float s = 0.0f; s < L; s += kStep * 0.6f) {
            const float k = s / L;
            const float rr = R * std::min(1.0f, 0.75f + 0.6f * k) * std::min(1.0f, 0.3f + 1.4f * (1.0f - k));
            t.disc(shank_end + dir * s, rr, Husk);
        }
        // The dry husk leaves open a little at the tip.
        for (int j = 0; j < 3; ++j) {
            const float a = float(j) * 2.1f + r.next();
            const Vec3 tipdir = normalize(dir + out * (0.3f * std::cos(a)) + up * (0.3f * std::sin(a)));
            t.rod(shank_end + dir * L, shank_end + dir * L + tipdir * (0.5f + 0.4f * r.next()), 0.03f, Husk);
        }
    }

    // Tassel: a central spike and branches that spread and droop, all dry.
    const Vec3 top = axis(H);
    t.rod(top, top + up * 2.6f + lean_v * 0.3f, 0.04f, Tassel);
    const int branches = 5 + int(r.next() * 4.0f);
    for (int j = 0; j < branches; ++j) {
        const float a = r.next() * 2.0f * kPi;
        const Vec3 o{std::cos(a), 0.0f, std::sin(a)};
        const Vec3 s0 = top + up * (0.3f + 0.6f * r.next());
        Vec3 p = s0;
        Vec3 dir = normalize(o + up * 0.9f);
        for (float s = 0.0f; s < 1.8f + 0.8f * r.next(); s += kStep * 0.8f) {
            t.put(p, Tassel);
            p = p + dir * (kStep * 0.8f);
            dir = normalize(dir - up * 0.012f);
        }
    }
}

// Stubble left behind by the combine: stalks cut 20-35 cm above the ground, broken stalks and
// shredded leaves lying on the soil.
void stubble(TileBuilder& t, float bx, float bz, Rng& r) {
    const float h = 1.6f + 1.2f * r.next();
    for (float y = 0.0f; y < h; y += kStep * 0.7f) t.disc(Vec3{bx, y, bz}, 0.11f, Stalk);
    // A ragged, split top.
    t.rod(Vec3{bx, h, bz}, Vec3{bx + 0.15f * (r.next() - 0.5f), h + 0.25f, bz + 0.15f * (r.next() - 0.5f)}, 0.04f, Stalk);
}

void residue(TileBuilder& t, Rng& r) {
    const float x = r.next() * float(CornField::kTileX), z = r.next() * float(CornField::kTileZ);
    const float a = r.next() * 2.0f * kPi;
    const Vec3 d{std::cos(a), 0.0f, std::sin(a)};
    if (r.next() < 0.35f) {
        // A broken piece of stalk.
        const Vec3 p{x, 0.1f, z};
        t.rod(p, p + d * (2.0f + 3.0f * r.next()), 0.09f, Stalk);
    } else {
        // A shredded leaf, flat on the ground.
        const Vec3 side{-d.z, 0.0f, d.x};
        const float len = 1.0f + 2.5f * r.next(), w = 0.25f + 0.25f * r.next();
        for (float u = 0.0f; u < len; u += kStep * 0.8f)
            for (float s = -w; s <= w; s += kStep * 0.8f) t.put(Vec3{x, 0.03f, z} + d * u + side * s, Leaf);
    }
}

} // namespace

CornField::CornField() {
    cut_.assign(size_t(kCornX1 - kCornX0) * size_t(kCornZ1 - kCornZ0), 0);
    standing_ = long(cut_.size());

    {
        TileBuilder t(kTileX, kTileY, kTileZ);
        for (int row = 0; row < kRows; ++row)
            for (int i = 0; i < kPerRow; ++i) {
                Rng r{seed_of(row, i, 1)};
                if (r.next() < 0.03f) continue; // a few missing plants
                const float x = kRowSpacing * (float(row) + 0.5f) + (r.next() - 0.5f) * 0.5f;
                const float z = kPlantSpacing * (float(i) + 0.5f) + (r.next() - 0.5f) * 0.6f;
                plant(t, x, z, r);
            }
        plants_ = t.finish();
    }
    {
        TileBuilder t(kTileX, kTileY, kTileZ);
        Rng r{seed_of(7, 7, 2)};
        for (int i = 0; i < 260; ++i) residue(t, r);
        for (int row = 0; row < kRows; ++row)
            for (int i = 0; i < kPerRow; ++i) {
                Rng rs{seed_of(row, i, 1)};
                if (rs.next() < 0.03f) continue;
                const float x = kRowSpacing * (float(row) + 0.5f) + (rs.next() - 0.5f) * 0.5f;
                const float z = kPlantSpacing * (float(i) + 0.5f) + (rs.next() - 0.5f) * 0.6f;
                Rng rr{seed_of(row, i, 3)};
                stubble(t, x, z, rr);
            }
        stubble_ = t.finish();
    }
}

bool CornField::harvested(int x, int z) const {
    if (x < kCornX0 || x >= kCornX1 || z < kCornZ0 || z >= kCornZ1) return false;
    return cut_[size_t(z - kCornZ0) * size_t(kCornX1 - kCornX0) + size_t(x - kCornX0)] != 0;
}

const DetailBlock* CornField::block(int x, int y, int z) const {
    if (x < kCornX0 || x >= kCornX1 || z < kCornZ0 || z >= kCornZ1 || y < 1 || y >= kCornTop) return nullptr;
    const int lx = x - kCornX0, lz = z - kCornZ0;
    // Each repeat of the block across the rows is shifted along them by its own amount.
    const int column = lx / kTileX;
    const uint32_t shift = seed_of(column, 0, 9) % uint32_t(kTileZ);
    const int tx = lx % kTileX, tz = int((uint32_t(lz) + shift) % uint32_t(kTileZ));
    const MicroTile& tile = cut_[size_t(lz) * size_t(kCornX1 - kCornX0) + size_t(lx)] ? stubble_ : plants_;
    return tile.at(tx, y - 1, tz);
}

float CornField::harvest(float cx, float cz, float yaw, float half_width, float half_depth) {
    const float fx = std::sin(yaw), fz = std::cos(yaw); // forward
    const float rx = -fz, rz = fx;                       // across
    const float reach = std::sqrt(half_width * half_width + half_depth * half_depth) + 1.0f;
    const int x0 = std::max(kCornX0, int(std::floor(cx - reach))), x1 = std::min(kCornX1 - 1, int(std::ceil(cx + reach)));
    const int z0 = std::max(kCornZ0, int(std::floor(cz - reach))), z1 = std::min(kCornZ1 - 1, int(std::ceil(cz + reach)));
    long count = 0;
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            const float dx = float(x) + 0.5f - cx, dz = float(z) + 0.5f - cz;
            if (std::fabs(dx * fx + dz * fz) > half_depth || std::fabs(dx * rx + dz * rz) > half_width) continue;
            uint8_t& c = cut_[size_t(z - kCornZ0) * size_t(kCornX1 - kCornX0) + size_t(x - kCornX0)];
            if (c) continue;
            c = 1;
            ++count;
        }
    standing_ -= count;
    return float(count) / (kBricksPerMeter * kBricksPerMeter);
}
