#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "detail.h"
#include "tile.h"
#include "vec3.h"
#include "world.h"

// Field of ripe, dry grain corn (maize), ready for the combine. Real sizes:
//   rows 75 cm apart, a plant every 19 cm along the row (about 70,000 plants per hectare),
//   plants 2.4-2.8 m tall with a 2.5 cm stalk, about 9 long leaves (75-90 cm, 8 cm wide)
//   that have dried and droop, one ear in its husk (22 cm) hanging from about 1.1 m, and a
//   dry tassel on top. Harvested ground keeps 20-35 cm stubble and some broken stalks and leaves.
//
// The plants are micro-voxels (8 per brick, 1.6 cm). A block of 8 rows x 8 m of plants is built
// once and repeated over the field, each repeat shifted along the rows so that it does not look
// the same. Every brick column of the field remembers whether it has been harvested.

inline constexpr int kCornX0 = 536, kCornX1 = 984; // plants grow in [x0, x1) x [z0, z1), rows along z
inline constexpr int kCornZ0 = 420, kCornZ1 = 932;
inline constexpr int kCornTop = 25;                 // the field volume is y = 1 .. kCornTop - 1

class CornField {
public:
    uint8_t part_material[4] = {CornStalk, CornLeaf, CornHusk, CornTassel};

    CornField();

    // Micro-voxels of a brick of the field, or nullptr if it holds none.
    const DetailBlock* block(int x, int y, int z) const;

    bool harvested(int x, int z) const;

    // Cuts the standing corn whose brick columns have their centre inside a rectangle on the
    // ground: centre, heading (forward = (sin yaw, 0, cos yaw)), half sizes across and along.
    // Returns the area cut, in square metres.
    float harvest(float cx, float cz, float yaw, float half_width, float half_depth);

    float standing_m2() const { return float(standing_) / (kBricksPerMeter * kBricksPerMeter); }
    float total_m2() const { return float((kCornX1 - kCornX0) * (kCornZ1 - kCornZ0)) / (kBricksPerMeter * kBricksPerMeter); }

    // Size of the repeated block, in bricks.
    static constexpr int kTileX = 48, kTileY = kCornTop - 1, kTileZ = 64;

private:
    MicroTile plants_, stubble_;
    std::vector<uint8_t> cut_;   // per brick column of the field: 1 = harvested
    long standing_ = 0;
};
