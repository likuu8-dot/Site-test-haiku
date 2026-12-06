#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "world.h"

// Wind over the farm: tree crowns, bushes and tall grass lean with the wind and sway,
// and gusts travel across the farm in the wind direction.
//
// The moving foliage is a list of voxels taken out of the world. Each frame they are put
// back with an offset, which grows with their height above the point where they are attached
// (the top of a crown moves more than its base, the tip of a grass blade more than its root).

inline constexpr float kWindDirX = 0.8f; // horizontal wind direction (unit vector)
inline constexpr float kWindDirZ = 0.6f;

// Gust strength at a point of the farm at a given time, 0 (calm) .. 1 (gust front).
float wind_gust(float x, float z, float time);

struct WindModel {
    struct Voxel {
        int16_t x, y, z;
        uint8_t material;
        float bend;      // offset in bricks at full sway: 0 at the root, largest at the top
        uint32_t group;  // index into anchors: one per crown or grass tuft, they sway together
    };
    struct Anchor {
        float x, z;      // where the group samples the gusts
        float phase;     // its own flutter phase, so neighbours do not move in step
    };

    World bare;          // the world without the moving foliage
    std::vector<Voxel> voxels;
    std::vector<Anchor> anchors;
    // Cells holding moved foliage in the drawn world, cleared at the next apply_wind.
    struct Cell {
        int16_t x, y, z;
    };
    std::vector<Cell> written;
    // Grass voxels of each column (key x << 16 | z), so mowing can find them.
    std::unordered_map<uint32_t, std::vector<uint32_t>> columns;
};

// Splits the world into static parts and moving foliage. Run once at start-up.
WindModel make_wind_model(const World& world);

// Moves the foliage in out (a copy of the world the model was made from, as left by the last
// apply_wind) to where the wind blows it at the given time. Only the foliage cells are touched,
// so the rest of the world is not copied every frame.
// strength 0 puts every voxel back where it was, 1 is a fresh breeze.
void apply_wind(World& out, WindModel& model, float time, float strength);

// Removes the moving foliage in a column (x, z) from y0 up, in the model and in out (grass mown
// with the scythe). Returns how many voxels went.
int remove_wind_column(WindModel& model, World& out, int x, int z, int y0);

// Call after out was set again to a fresh copy of the world the model was made from.
void reset_wind(WindModel& model);
