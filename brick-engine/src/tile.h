#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "detail.h"
#include "vec3.h"

// A block of bricks filled with micro-voxels that is repeated over an area (a field, a meadow):
// it is built once, and any number of bricks can use it. x and z wrap around.
struct MicroTile {
    int nx = 0, ny = 0, nz = 0;
    std::vector<int32_t> index;     // per brick: block number, -1 = empty
    std::vector<DetailBlock> blocks;
    const DetailBlock* at(int x, int y, int z) const {
        const int32_t i = index[size_t((y * nz + z) * nx + x)];
        return i < 0 ? nullptr : &blocks[size_t(i)];
    }
};

// Draws into a MicroTile, one micro-voxel at a time. Positions are in bricks; x and z wrap
// around, so a plant at the edge continues on the other side and the tile repeats seamlessly.
class TileBuilder {
public:
    TileBuilder(int nx, int ny, int nz)
        : nx_(nx), ny_(ny), nz_(nz), MX(nx * kMicro), MY(ny * kMicro), MZ(nz * kMicro),
          parts_(size_t(MX) * size_t(MY) * size_t(MZ), 0xff) {}

    static int micro(float v) { return int(std::floor(v * float(kMicro))); }

    void put_micro(int mx, int my, int mz, int part) {
        if (my < 0 || my >= MY) return;
        mx = ((mx % MX) + MX) % MX;
        mz = ((mz % MZ) + MZ) % MZ;
        parts_[(size_t(my) * size_t(MZ) + size_t(mz)) * size_t(MX) + size_t(mx)] = uint8_t(part);
    }
    void put(Vec3 p, int part) { put_micro(micro(p.x), micro(p.y), micro(p.z), part); }

    // All micro-voxels within r of a point (at least the one it is in).
    void disc(Vec3 c, float r, int part) {
        const float step = 1.0f / float(kMicro);
        put(c, part);
        if (r < step * 0.5f) return;
        for (int my = micro(c.y - r); my <= micro(c.y + r); ++my)
            for (int mz = micro(c.z - r); mz <= micro(c.z + r); ++mz)
                for (int mx = micro(c.x - r); mx <= micro(c.x + r); ++mx) {
                    const Vec3 q{(float(mx) + 0.5f) * step, (float(my) + 0.5f) * step, (float(mz) + 0.5f) * step};
                    const Vec3 d = q - c;
                    if (dot(d, d) <= r * r) put_micro(mx, my, mz, part);
                }
    }
    // A round rod from a to b with radius r.
    void rod(Vec3 a, Vec3 b, float r, int part) {
        const float step = 1.0f / float(kMicro);
        const float len = length(b - a);
        const int n = std::max(1, int(len / (step * 0.7f)));
        for (int i = 0; i <= n; ++i) disc(a + (b - a) * (float(i) / float(n)), r, part);
    }

    MicroTile finish() const {
        MicroTile t;
        t.nx = nx_;
        t.ny = ny_;
        t.nz = nz_;
        t.index.assign(size_t(nx_) * size_t(ny_) * size_t(nz_), -1);
        for (int by = 0; by < ny_; ++by)
            for (int bz = 0; bz < nz_; ++bz)
                for (int bx = 0; bx < nx_; ++bx) {
                    DetailBlock b{};
                    bool any = false;
                    for (int ly = 0; ly < kMicro; ++ly)
                        for (int lz = 0; lz < kMicro; ++lz)
                            for (int lx = 0; lx < kMicro; ++lx) {
                                const int mx = bx * kMicro + lx, my = by * kMicro + ly, mz = bz * kMicro + lz;
                                const uint8_t p = parts_[(size_t(my) * size_t(MZ) + size_t(mz)) * size_t(MX) + size_t(mx)];
                                if (p == 0xff) continue;
                                DetailGrid::set(b, lx, ly, lz, p);
                                any = true;
                            }
                    if (!any) continue;
                    t.index[size_t((by * nz_ + bz) * nx_ + bx)] = int32_t(t.blocks.size());
                    t.blocks.push_back(b);
                }
        return t;
    }

private:
    int nx_, ny_, nz_;
    int MX, MY, MZ;
    std::vector<uint8_t> parts_;
};
