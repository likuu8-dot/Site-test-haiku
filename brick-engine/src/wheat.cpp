#include "wheat.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

#include "vec3.h"
#include "wind.h"

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kRowSpacing = 1.0f;    // 12.5 cm between rows
constexpr float kPlantSpacing = 0.35f; // 4.4 cm between plants along a row
constexpr float kRow0 = float(kFieldZ0) + 0.5f;
constexpr int kRows = int(float(kFieldZ1 - kFieldZ0) / kRowSpacing);
constexpr int kCols = int(float(kFieldX1 - kFieldX0) / kPlantSpacing);
constexpr float kStep = 1.0f / float(kMicro);
constexpr float kBend = 0.6f; // how far the top of a plant moves in a fresh breeze, in bricks (7.5 cm)
constexpr int kReach = 2;     // bricks a plant can reach from its row, along z
// Rows are drawn in groups. Two groups of the same parity are at least one group apart,
// more than twice the reach, so they never write the same brick.
constexpr int kGroupRows = (2 * kReach + int(kRowSpacing)) / int(kRowSpacing);
static_assert(float(kGroupRows) * kRowSpacing >= 2.0f * kReach + 1.0f, "row groups too close");

enum Part { Stem = 0, Ear = 1, Awn = 2, Leaf = 3 };

// Small deterministic random generator, one per plant.
struct Rng {
    uint32_t s;
    float next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return float(s & 0xffffffu) / 16777216.0f;
    }
};

uint32_t plant_seed(int row, int col) {
    uint32_t h = uint32_t(row) * 0x9E3779B1u ^ uint32_t(col) * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return h | 1u;
}

int micro(float v) { return int(std::floor(v * float(kMicro))); }

// Columns mown with the scythe, one byte per brick column of the field.
std::vector<uint8_t>& cut_mask() {
    static std::vector<uint8_t> m(size_t(kFieldX1 - kFieldX0) * size_t(kFieldZ1 - kFieldZ0), 0);
    return m;
}
bool is_cut(float x, float z) {
    const int cx = int(std::floor(x)) - kFieldX0, cz = int(std::floor(z)) - kFieldZ0;
    if (cx < 0 || cz < 0 || cx >= kFieldX1 - kFieldX0 || cz >= kFieldZ1 - kFieldZ0) return false;
    return cut_mask()[size_t(cz) * size_t(kFieldX1 - kFieldX0) + size_t(cx)] != 0;
}

// Writes micro-voxels with blocks from its own pool. It remembers the last brick,
// since a plant writes many micro-voxels in a row into the same one.
class Writer {
public:
    Writer(DetailGrid& grid, int pool) : grid_(grid), pool_(pool) {}

    void put_micro(int mx, int my, int mz, int part) {
        if (mx < 0 || my < 0 || mz < 0) return;
        const int cx = mx / kMicro, cy = my / kMicro, cz = mz / kMicro;
        if (cx != cx_ || cy != cy_ || cz != cz_) {
            block_ = grid_.write_block(pool_, cx, cy, cz);
            cx_ = cx;
            cy_ = cy;
            cz_ = cz;
        }
        if (block_) DetailGrid::set(*block_, mx % kMicro, my % kMicro, mz % kMicro, part);
    }
    void put(Vec3 p, int part) { put_micro(micro(p.x), micro(p.y), micro(p.z), part); }

private:
    DetailGrid& grid_;
    int pool_;
    DetailBlock* block_ = nullptr;
    int cx_ = -1, cy_ = -1, cz_ = -1;
};

void draw_plant(Writer& w, int row, int col, float time, float strength) {
    Rng r{plant_seed(row, col)};
    if (r.next() < 0.06f) return; // a few gaps in the rows

    const float bx = float(kFieldX0) + (float(col) + 0.5f) * kPlantSpacing + (r.next() - 0.5f) * 0.2f;
    const float bz = kRow0 + float(row) * kRowSpacing + (r.next() - 0.5f) * 0.15f;
    if (is_cut(bx, bz)) {
        // Mown: a stiff stubble 5-8 cm high, cut at a slant.
        const float h = 0.4f + 0.25f * r.next();
        for (float y = 0.0f; y < h; y += kStep * 0.9f) w.put(Vec3{bx, 1.0f + y, bz}, Stem);
        return;
    }
    const float H = 6.0f + 1.2f * r.next(); // 75-90 cm up to the top of the ear
    const float E = 0.68f + 0.12f * r.next(); // ear 8.5-10 cm
    const float face = r.next() * 2.0f * kPi;
    const Vec3 f{std::cos(face), 0.0f, std::sin(face)};  // the wide side of the ear
    const Vec3 n{-std::sin(face), 0.0f, std::cos(face)}; // its thin side

    // Ripe ears are heavy and nod a little, each plant in its own direction.
    const float lean_dir = r.next() * 2.0f * kPi, lean_len = 0.06f + 0.12f * r.next();
    const Vec3 lean{std::cos(lean_dir) * lean_len, 0.0f, std::sin(lean_dir) * lean_len};

    // Wind: lean with the wind, more in a gust, plus a flutter that runs along the field.
    const float phase = r.next() * 0.8f;
    const float g = wind_gust(bx, bz, time);
    const float along = strength * (0.25f + 0.75f * g +
                        0.25f * std::sin(2.1f * time + 0.11f * bx + 0.07f * bz + phase) * (0.4f + 0.6f * g));
    const float across = strength * 0.2f * std::sin(1.3f * time + 0.09f * bx - 0.05f * bz + 3.0f * phase) *
                         (0.3f + 0.7f * g);
    const Vec3 wind{kBend * (along * kWindDirX - across * kWindDirZ), 0.0f,
                    kBend * (along * kWindDirZ + across * kWindDirX)};

    // The stem bends as a curve: its top moves by wind + lean. It keeps its length, so the
    // more it bends, the lower the top gets.
    const Vec3 top = wind + lean;
    const float sy = std::max(0.6f, 1.0f - 2.0f * dot(top, top) / (3.0f * H * H));
    const auto axis = [&](float yr) {
        const float h = yr / H;
        return Vec3{bx, 1.0f + yr * sy, bz} + wind * (h * h) + lean * (h * h * h);
    };
    const Vec3 tip_slope = (wind * 2.0f + lean * 3.0f) * (1.0f / H); // horizontal drift per unit of height

    // Stem: one micro-voxel (3 mm) thick, connected when it leans.
    const float ear0 = H - E;
    int pmx = INT_MIN, pmz = 0;
    for (float yr = 0.0f; yr < ear0 + 0.3f; yr += kStep * 0.9f) {
        const Vec3 p = axis(yr);
        const int mx = micro(p.x), my = micro(p.y), mz = micro(p.z);
        if (pmx != INT_MIN)
            while (pmx != mx || pmz != mz) {
                pmx += (mx > pmx) - (mx < pmx);
                pmz += (mz > pmz) - (mz < pmz);
                w.put_micro(pmx, my, pmz, Stem);
            }
        w.put_micro(mx, my, mz, Stem);
        pmx = mx;
        pmz = mz;
    }

    // Ear: flat, about 1.2 x 0.8 cm, thinner at both ends, with bumps for ~19 spikelets.
    // One cross-section per layer of micro-voxels.
    for (int my = micro(axis(ear0).y); my <= micro(axis(H).y); ++my) {
        const float yr = ((float(my) + 0.5f) * kStep - 1.0f) / sy;
        const float t = std::clamp((yr - ear0) / E, 0.0f, 1.0f);
        const Vec3 c = axis(yr);
        const float taper = std::min(1.0f, 0.55f + 3.0f * t) * std::min(1.0f, 0.35f + 2.5f * (1.0f - t));
        const float bump = 0.8f + 0.2f * std::fabs(std::sin(kPi * t * 9.5f));
        const float rw = 0.09f * taper * bump, rt = 0.06f * taper;
        const float inv_w = 1.0f / (rw * rw), inv_t = 1.0f / (rt * rt);
        for (int mz = micro(c.z - rw); mz <= micro(c.z + rw); ++mz)
            for (int mx = micro(c.x - rw); mx <= micro(c.x + rw); ++mx) {
                const float dx = (float(mx) + 0.5f) * kStep - c.x, dz = (float(mz) + 0.5f) * kStep - c.z;
                const float a = dx * f.x + dz * f.z, b = dx * n.x + dz * n.z;
                if (a * a * inv_w + b * b * inv_t <= 1.0f) w.put_micro(mx, my, mz, Ear);
            }
        w.put_micro(micro(c.x), my, micro(c.z), Ear); // never thinner than one micro-voxel
    }

    // Awns: stiff bristles, about 6 cm, one from each upper spikelet, on alternate edges of the
    // ear, fanning out more towards the top. One more at the tip.
    const float awn_len = 0.4f + 0.16f * r.next();
    const Vec3 up{0.0f, 1.0f, 0.0f};
    for (int j = 0; j < 6; ++j) {
        const float side = (j % 2 == 0) ? -1.0f : 1.0f;
        const Vec3 start = axis(ear0 + E * (0.3f + 0.12f * float(j))) + f * (0.06f * side);
        const Vec3 dir = normalize(up + f * ((0.35f + 0.04f * float(j)) * side) + n * (0.06f * side) + tip_slope);
        for (float s = 0.0f; s < awn_len; s += 0.06f) w.put(start + dir * s, Awn);
    }
    {
        const Vec3 dir = normalize(up + tip_slope);
        for (float s = 0.0f; s < awn_len * 0.9f; s += 0.06f) w.put(axis(H) + dir * s, Awn);
    }

    // Two dry leaves on opposite sides of the stem: they rise, then droop.
    const float leaf_dir = r.next() * 2.0f * kPi;
    for (int k = 0; k < 2; ++k) {
        const float a = leaf_dir + float(k) * kPi + (r.next() - 0.5f) * 0.6f;
        const Vec3 d{std::cos(a), 0.0f, std::sin(a)};
        const Vec3 side{-std::sin(a), 0.0f, std::cos(a)};
        const float len = 0.72f + 0.24f * r.next();
        Vec3 p = axis(H * (0.36f + 0.2f * float(k) + 0.05f * r.next()));
        float pitch = 0.75f;
        for (float u = 0.0f; u < len; u += 0.06f) {
            const float hw = 0.06f * std::sqrt(1.0f - u / len);
            for (float s = -hw; s <= hw; s += 0.06f) w.put(p + side * s, Leaf);
            w.put(p, Leaf);
            p = p + (d * std::cos(pitch) + up * std::sin(pitch)) * 0.06f;
            pitch -= 0.14f;
        }
    }
}

} // namespace

void mark_wheat_volume(World& w) {
    for (int y = 1; y < kWheatTop; ++y)
        for (int z = kFieldZ0 - kFieldMargin; z < kFieldZ1 + kFieldMargin; ++z)
            for (int x = kFieldX0 - kFieldMargin; x < kFieldX1 + kFieldMargin; ++x) {
                const uint8_t m = w.get(x, y, z);
                if (m == Empty || m == TallGrass || m == FlowerPink || m == FlowerYellow || m == FlowerWhite)
                    w.set(x, y, z, Wheat);
            }
}

void build_wheat(DetailGrid& grid, float time, float strength, int threads) {
    if (threads <= 0) threads = int(std::max(1u, std::thread::hardware_concurrency()));
    const int z0 = kFieldZ0 - kFieldMargin;
    const int nz = kFieldZ1 - kFieldZ0 + 2 * kFieldMargin;
    if (grid.pools() != threads)
        grid.resize(kFieldX0 - kFieldMargin, 0, z0, kFieldX1 - kFieldX0 + 2 * kFieldMargin, kWheatTop, nz, threads);
    grid.clear();
    grid.part_material[Stem] = WheatStem;
    grid.part_material[Ear] = WheatEar;
    grid.part_material[Awn] = WheatAwn;
    grid.part_material[Leaf] = WheatLeaf;

    // Two passes: first the even groups of rows, then the odd ones. Within a pass the
    // groups are far enough apart to be drawn by different threads at the same time.
    const int groups = (kRows + kGroupRows - 1) / kGroupRows;
    for (int parity = 0; parity < 2; ++parity) {
        std::atomic<int> next{parity};
        std::vector<std::thread> workers;
        for (int j = 0; j < threads; ++j)
            workers.emplace_back([&, j] {
                Writer w(grid, j);
                for (int g = next.fetch_add(2); g < groups; g = next.fetch_add(2))
                    for (int row = g * kGroupRows; row < std::min(kRows, (g + 1) * kGroupRows); ++row)
                        for (int col = 0; col < kCols; ++col) draw_plant(w, row, col, time, strength);
            });
        for (auto& t : workers) t.join();
    }
}

bool cut_wheat(int x, int z) {
    const int cx = x - kFieldX0, cz = z - kFieldZ0;
    if (cx < 0 || cz < 0 || cx >= kFieldX1 - kFieldX0 || cz >= kFieldZ1 - kFieldZ0) return false;
    uint8_t& c = cut_mask()[size_t(cz) * size_t(kFieldX1 - kFieldX0) + size_t(cx)];
    if (c) return false;
    c = 1;
    return true;
}

bool wheat_is_cut(int x, int z) { return is_cut(float(x) + 0.5f, float(z) + 0.5f); }
