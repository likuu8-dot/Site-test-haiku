#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// One brick is a 2.5 cm cube. World coordinates are in brick units.
inline constexpr float kBrickCm = 2.5f;

enum : uint8_t {
    Empty = 0,
    Grass,
    Dirt,
    Sand,
    Stone,
    Water,
    Wood,
    Leaves,
    BarnRed,
    Roof,
    Plank,       // white painted wood
    Glass,
    Metal,
    Hay,
    Wheat,       // volume of the wheat field: its plants are micro-voxels (see detail.h)
    FlowerPink,
    FlowerYellow,
    FlowerWhite,
    TractorPaint, // body paint of the tractor (green)
    Tire,
    Rim,          // wheel rims (red)
    Headlight,
    Brick,
    TallGrass,
    PineLeaves,
    WheatStem,   // parts of the wheat plants, drawn with micro-voxels
    WheatEar,
    WheatAwn,
    WheatLeaf,
    Chassis,      // dark grey frame, axles and linkage
    BlackTrim,    // black cab posts, mirrors, steps
    MaterialCount,
};

// Dense 3D grid of bricks. Each cell stores a material id (0 = empty).
// Layout: x is the fastest axis, then z, then y. y is "up".
class DetailGrid;
class RayObject;

class World {
public:
    // Micro-voxels for the Wheat bricks. Without it, Wheat bricks are drawn as solid bricks.
    const DetailGrid* detail = nullptr;
    // An object traced in its own space on top of the grid, such as the tractor. Optional.
    const RayObject* object = nullptr;

    World(int nx, int ny, int nz);

    int nx() const { return nx_; }
    int ny() const { return ny_; }
    int nz() const { return nz_; }

    bool inside(int x, int y, int z) const;
    uint8_t get(int x, int y, int z) const;          // Empty outside the grid
    void set(int x, int y, int z, uint8_t material); // ignored outside the grid
    void fill_box(int x0, int y0, int z0, int x1, int y1, int z1, uint8_t material); // inclusive

private:
    int nx_, ny_, nz_;
    std::vector<uint8_t> cells_;
};
