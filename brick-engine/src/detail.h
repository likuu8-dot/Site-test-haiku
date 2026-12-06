#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>

// Smaller voxels inside some bricks: each brick of a region can hold an 8x8x8 grid of
// micro-voxels (3.1 mm each). Each micro-voxel is empty or one of 4 parts; part_material
// says which material each part is drawn with.
//
// Only bricks that contain something get a block. Each thread allocates blocks from its own
// pool, so several threads can fill bricks at once, as long as no two of them write the same
// brick at the same time. Blocks never move once allocated.
inline constexpr int kMicro = 8; // micro-voxels per brick along each axis

struct DetailBlock {
    // Bit (z * 8 + x) of word [y] is micro-voxel (x, y, z) of the brick.
    uint64_t occupied[kMicro];
    uint64_t part_lo[kMicro];  // the part index, 2 bits per micro-voxel
    uint64_t part_hi[kMicro];
};

class DetailGrid {
public:
    uint8_t part_material[4] = {0, 0, 0, 0};

    // Bricks [x0, x0 + nx) x [y0, y0 + ny) x [z0, z0 + nz) can hold micro-voxels.
    void resize(int x0, int y0, int z0, int nx, int ny, int nz, int pools) {
        x0_ = x0; y0_ = y0; z0_ = z0;
        nx_ = nx; ny_ = ny; nz_ = nz;
        index_.assign(size_t(nx) * size_t(ny) * size_t(nz), 0u);
        pools_.clear();
        pools_.resize(size_t(std::max(1, pools)));
        // Room for every chunk a pool could ever need, so its list of chunks never moves:
        // other threads read blocks of a pool while its owner adds chunks.
        const size_t max_chunks = index_.size() / Pool::kChunk + 1;
        for (auto& p : pools_) p.chunks.reserve(max_chunks);
    }
    int pools() const { return int(pools_.size()); }

    // Removes every micro-voxel. Memory is kept for the next fill.
    void clear() {
        std::fill(index_.begin(), index_.end(), 0u);
        for (auto& p : pools_) p.used = 0;
    }

    // Block of a brick, or nullptr if the brick holds no micro-voxels.
    const DetailBlock* block(int x, int y, int z) const {
        const int i = cell(x, y, z);
        if (i < 0 || index_[size_t(i)] == 0u) return nullptr;
        return pools_[index_[size_t(i)] >> 24].at((index_[size_t(i)] & 0xffffffu) - 1u);
    }

    // Block of a brick for writing, created from the given pool if needed; nullptr outside
    // the region. Nobody else may write the same brick at the same time.
    DetailBlock* write_block(int pool, int x, int y, int z) {
        const int i = cell(x, y, z);
        if (i < 0) return nullptr;
        uint32_t& v = index_[size_t(i)];
        if (v == 0u) {
            Pool& p = pools_[size_t(pool)];
            *p.add() = DetailBlock{};
            v = (uint32_t(pool) << 24) | p.used;
        }
        return pools_[v >> 24].at((v & 0xffffffu) - 1u);
    }

    // Sets micro-voxel (lx, ly, lz) of a block (0..7 each) to a part.
    static void set(DetailBlock& b, int lx, int ly, int lz, int part) {
        const uint64_t bit = uint64_t(1) << (lz * kMicro + lx);
        b.occupied[ly] |= bit;
        b.part_lo[ly] = (part & 1) ? (b.part_lo[ly] | bit) : (b.part_lo[ly] & ~bit);
        b.part_hi[ly] = (part & 2) ? (b.part_hi[ly] | bit) : (b.part_hi[ly] & ~bit);
    }

private:
    int cell(int x, int y, int z) const {
        x -= x0_; y -= y0_; z -= z0_;
        if (x < 0 || y < 0 || z < 0 || x >= nx_ || y >= ny_ || z >= nz_) return -1;
        return (y * nz_ + z) * nx_ + x;
    }

    // Blocks in chunks that are kept from one fill to the next, so pointers stay valid.
    struct Pool {
        static constexpr uint32_t kChunk = 4096;
        std::vector<std::unique_ptr<DetailBlock[]>> chunks;
        uint32_t used = 0;
        DetailBlock* at(uint32_t i) const { return &chunks[i / kChunk][i % kChunk]; }
        DetailBlock* add() {
            if (used == uint32_t(chunks.size()) * kChunk) chunks.emplace_back(new DetailBlock[kChunk]);
            return at(used++);
        }
    };

    int x0_ = 0, y0_ = 0, z0_ = 0, nx_ = 0, ny_ = 0, nz_ = 0;
    std::vector<uint32_t> index_; // (pool << 24) | (block + 1), 0 = none
    std::vector<Pool> pools_;
};
