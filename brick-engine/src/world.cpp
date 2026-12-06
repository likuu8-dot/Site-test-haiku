#include "world.h"

World::World(int nx, int ny, int nz)
    : nx_(nx), ny_(ny), nz_(nz),
      cnx_((nx + 7) >> kChunkShift), cny_((ny + 7) >> kChunkShift), cnz_((nz + 7) >> kChunkShift),
      cells_(size_t(nx) * size_t(ny) * size_t(nz), uint8_t(Empty)),
      chunk_count_(size_t(cnx_) * size_t(cny_) * size_t(cnz_), 0) {}

bool World::inside(int x, int y, int z) const {
    return x >= 0 && y >= 0 && z >= 0 && x < nx_ && y < ny_ && z < nz_;
}

uint8_t World::get(int x, int y, int z) const {
    if (!inside(x, y, z)) return Empty;
    return cells_[(size_t(y) * size_t(nz_) + size_t(z)) * size_t(nx_) + size_t(x)];
}

void World::set(int x, int y, int z, uint8_t material) {
    if (!inside(x, y, z)) return;
    uint8_t& c = cells_[(size_t(y) * size_t(nz_) + size_t(z)) * size_t(nx_) + size_t(x)];
    if ((c == Empty) != (material == Empty)) {
        uint16_t& n = chunk_count_[(size_t(y >> kChunkShift) * size_t(cnz_) + size_t(z >> kChunkShift)) * size_t(cnx_) +
                                   size_t(x >> kChunkShift)];
        if (material == Empty) --n;
        else ++n;
    }
    c = material;
}

void World::fill_box(int x0, int y0, int z0, int x1, int y1, int z1, uint8_t material) {
    for (int y = y0; y <= y1; ++y)
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x)
                set(x, y, z, material);
}
