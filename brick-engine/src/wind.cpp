#include "wind.h"

#include <algorithm>
#include <cmath>

namespace {

bool is_leaf(uint8_t m) { return m == Leaves || m == PineLeaves; }

float hash_phase(int x, int z) {
    uint32_t h = uint32_t(x) * 73856093u ^ uint32_t(z) * 19349663u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return float(h & 0xffffu) / 65535.0f * 6.2831853f;
}

} // namespace

float wind_gust(float x, float z, float time) {
    const float u = x * kWindDirX + z * kWindDirZ;   // along the wind
    const float v = -x * kWindDirZ + z * kWindDirX;  // across it
    // Gust fronts about 5 m apart, moving at about 1.3 m/s, slightly wavy across the wind.
    const float front = 0.5f + 0.5f * std::sin(u * 0.03f - time * 1.6f + 1.5f * std::sin(v * 0.013f + 0.2f * time));
    // Slow changes, so some gusts are stronger than others.
    const float swell = 0.6f + 0.4f * std::sin(0.23f * time + v * 0.004f);
    return front * front * front * swell;
}

WindModel make_wind_model(const World& world) {
    WindModel m{world, {}, {}, {}, {}};
    World& bare = m.bare;
    const int nx = world.nx(), ny = world.ny(), nz = world.nz();

    // Leaves: each connected crown (or bush) is one group. Its voxels bend more towards the top,
    // and tall crowns move more than low bushes.
    std::vector<uint8_t> seen(size_t(nx) * size_t(ny) * size_t(nz), 0);
    const auto index = [&](int x, int y, int z) { return (size_t(y) * size_t(nz) + size_t(z)) * size_t(nx) + size_t(x); };
    std::vector<int> stack;
    std::vector<WindModel::Voxel> crown;
    for (int y = 0; y < ny; ++y)
        for (int z = 0; z < nz; ++z)
            for (int x = 0; x < nx; ++x) {
                if (seen[index(x, y, z)] || !is_leaf(world.get(x, y, z))) continue;

                // Flood fill one crown (6-connected).
                crown.clear();
                stack.assign({x, y, z});
                seen[index(x, y, z)] = 1;
                int ymin = y, ymax = y;
                double sx = 0.0, sz = 0.0;
                while (!stack.empty()) {
                    const int cz = stack.back(); stack.pop_back();
                    const int cy = stack.back(); stack.pop_back();
                    const int cx = stack.back(); stack.pop_back();
                    crown.push_back({int16_t(cx), int16_t(cy), int16_t(cz), world.get(cx, cy, cz), 0.0f, 0});
                    ymin = std::min(ymin, cy);
                    ymax = std::max(ymax, cy);
                    sx += cx;
                    sz += cz;
                    // Neighbours up to 2 bricks apart, so a crown with gaps stays one group.
                    static const int n[18][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1},
                                                 {2, 0, 0}, {-2, 0, 0}, {0, 2, 0}, {0, -2, 0}, {0, 0, 2}, {0, 0, -2},
                                                 {1, 1, 0}, {-1, 1, 0}, {0, 1, 1}, {0, 1, -1}, {1, 0, 1}, {-1, 0, -1}};
                    for (const auto& d : n) {
                        const int ax = cx + d[0], ay = cy + d[1], az = cz + d[2];
                        if (!world.inside(ax, ay, az) || seen[index(ax, ay, az)] || !is_leaf(world.get(ax, ay, az))) continue;
                        seen[index(ax, ay, az)] = 1;
                        stack.insert(stack.end(), {ax, ay, az});
                    }
                }

                const float cx = float(sx / double(crown.size())), cz = float(sz / double(crown.size()));
                // The forest belt round the farm stands still: it is far from the camera, and it
                // would cost a lot of work every frame.
                const float border = 90.0f;
                if (cx < border || cz < border || cx > float(nx) - border || cz > float(nz) - border) continue;
                const uint32_t group = uint32_t(m.anchors.size());
                m.anchors.push_back({cx, cz, hash_phase(int(cx), int(cz))});
                const float size = std::clamp(float(ymax) / 100.0f, 0.3f, 1.0f); // tall trees sway more
                const float span = float(ymax - ymin + 1);
                for (WindModel::Voxel& v : crown) {
                    const float up = float(v.y - ymin + 1) / span;
                    v.bend = 3.0f * size * (0.35f + 0.65f * up);
                    v.group = group;
                    bare.set(v.x, v.y, v.z, Empty);
                    m.voxels.push_back(v);
                }
            }

    // Tall grass and reeds: the root (y = 1) stays, the voxels above it bend.
    for (int z = 0; z < nz; ++z)
        for (int x = 0; x < nx; ++x) {
            if (world.get(x, 2, z) != TallGrass) continue;
            const uint32_t group = uint32_t(m.anchors.size());
            m.anchors.push_back({float(x), float(z), hash_phase(x, z)});
            for (int y = 2; y < ny && world.get(x, y, z) == TallGrass; ++y) {
                m.columns[uint32_t(x) << 16 | uint32_t(z)].push_back(uint32_t(m.voxels.size()));
                m.voxels.push_back({int16_t(x), int16_t(y), int16_t(z), TallGrass, 0.6f * float(y - 1), group});
                bare.set(x, y, z, Empty);
            }
        }
    reset_wind(m);
    return m;
}

void reset_wind(WindModel& m) {
    m.written.clear();
    for (const WindModel::Voxel& v : m.voxels) m.written.push_back({v.x, v.y, v.z});
}

void apply_wind(World& out, WindModel& m, float time, float strength) {
    for (const WindModel::Cell& c : m.written) out.set(c.x, c.y, c.z, m.bare.get(c.x, c.y, c.z));
    m.written.clear();

    // One offset per group: lean with the wind, more in a gust, plus a flutter along
    // and across the wind.
    std::vector<float> along(m.anchors.size()), across(m.anchors.size());
    for (size_t i = 0; i < m.anchors.size(); ++i) {
        const WindModel::Anchor& a = m.anchors[i];
        const float g = wind_gust(a.x, a.z, time);
        along[i] = strength * (0.25f + 0.75f * g + 0.25f * std::sin(2.1f * time + a.phase) * (0.4f + 0.6f * g));
        across[i] = strength * 0.25f * std::sin(1.3f * time + 1.7f * a.phase) * (0.3f + 0.7f * g);
    }

    for (const WindModel::Voxel& v : m.voxels) {
        if (v.material == Empty) continue; // cut down (mown with the scythe)
        const float a = along[v.group] * v.bend, c = across[v.group] * v.bend;
        const int x = v.x + int(std::lround(a * kWindDirX - c * kWindDirZ));
        const int z = v.z + int(std::lround(a * kWindDirZ + c * kWindDirX));
        if (out.get(x, v.y, z) == Empty) { // never into trunks or walls
            out.set(x, v.y, z, v.material);
            m.written.push_back({int16_t(x), v.y, int16_t(z)});
        }
    }
}

int remove_wind_column(WindModel& m, World& out, int x, int z, int y0) {
    const auto it = m.columns.find(uint32_t(x) << 16 | uint32_t(z));
    if (it == m.columns.end()) return 0;
    int n = 0;
    for (const uint32_t i : it->second) {
        WindModel::Voxel& v = m.voxels[i];
        if (v.y < y0 || v.material == Empty) continue;
        v.material = Empty;
        m.bare.set(v.x, v.y, v.z, Empty);
        if (out.get(v.x, v.y, v.z) == TallGrass) out.set(v.x, v.y, v.z, Empty);
        ++n;
    }
    return n;
}
