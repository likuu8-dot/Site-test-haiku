#include "world.h"

#include <cstdint>

World::World(int nx, int ny, int nz)
    : nx_(nx), ny_(ny), nz_(nz), cells_(size_t(nx) * size_t(ny) * size_t(nz), uint8_t(Empty)) {}

bool World::inside(int x, int y, int z) const {
    return x >= 0 && y >= 0 && z >= 0 && x < nx_ && y < ny_ && z < nz_;
}

uint8_t World::get(int x, int y, int z) const {
    if (!inside(x, y, z)) return Empty;
    return cells_[(size_t(y) * size_t(nz_) + size_t(z)) * size_t(nx_) + size_t(x)];
}

void World::set(int x, int y, int z, uint8_t material) {
    if (!inside(x, y, z)) return;
    cells_[(size_t(y) * size_t(nz_) + size_t(z)) * size_t(nx_) + size_t(x)] = material;
}

void World::fill_box(int x0, int y0, int z0, int x1, int y1, int z1, uint8_t material) {
    for (int y = y0; y <= y1; ++y)
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x)
                set(x, y, z, material);
}

World make_demo_world() {
    World w(48, 24, 48);

    // Floor (y = 0).
    w.fill_box(0, 0, 0, 47, 0, 47, Grass);

    // Four stone pillars.
    const int pillars[4][2] = {{6, 6}, {41, 6}, {6, 41}, {41, 41}};
    for (const auto& p : pillars)
        w.fill_box(p[0], 1, p[1], p[0] + 2, 9, p[1] + 2, Stone);

    // Brick wall with a gap.
    w.fill_box(4, 1, 30, 19, 5, 30, Brick);
    w.fill_box(25, 1, 30, 43, 5, 30, Brick);

    // Stepped sand pyramid in the middle.
    for (int layer = 0; layer < 6; ++layer) {
        const int half = 5 - layer;
        w.fill_box(24 - half, 1 + layer, 24 - half, 24 + half, 1 + layer, 24 + half, Sand);
    }

    // Wooden tower.
    w.fill_box(13, 1, 37, 14, 12, 38, Wood);

    // Loose scattered bricks on the floor (deterministic LCG).
    uint32_t seed = 12345u;
    for (int i = 0; i < 60; ++i) {
        seed = seed * 1664525u + 1013904223u;
        const int x = int((seed >> 8) % 48u);
        seed = seed * 1664525u + 1013904223u;
        const int z = int((seed >> 8) % 48u);
        if (w.get(x, 1, z) == Empty)
            w.set(x, 1, z, (i % 2) ? uint8_t(Sand) : uint8_t(Brick));
    }

    return w;
}
