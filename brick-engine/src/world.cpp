#include "world.h"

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
