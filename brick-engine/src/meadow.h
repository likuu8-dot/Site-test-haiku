#pragma once

#include <cstdint>

#include "detail.h"
#include "tile.h"
#include "world.h"

// Blades of grass and wildflowers in micro-voxels (1.6 cm), for the TallGrass and Flower bricks:
// each such brick shows its part of a repeated block of grass blades, or one small flower
// (a stem, petals and a centre) among a few blades. The bricks themselves still move in the wind.
class Meadow {
public:
    Meadow();

    // Micro-voxels of a TallGrass or Flower brick (material m) at (x, y, z), or nullptr.
    const DetailBlock* block(uint8_t m, int x, int y, int z) const;

    // Material of a part of the block returned for a brick of material m.
    uint8_t part_material(uint8_t m, int part) const;

private:
    MicroTile grass_;
    MicroTile flowers_[4];
};
