#pragma once

#include <cstdint>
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
};

// Splits the world into static parts and moving foliage. Run once at start-up.
WindModel make_wind_model(const World& world);

// Writes bare + foliage blown by the wind at the given time into out.
// strength 0 puts every voxel back where it was, 1 is a fresh breeze.
void apply_wind(World& out, const WindModel& model, float time, float strength);
