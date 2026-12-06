#pragma once

#include <vector>

#include "corn.h"
#include "vec3.h"
#include "wind.h"
#include "world.h"

// Mowing with the scythe. A stroke sweeps the blade over a band of ground in front of the
// farmer, 0.95 to 1.5 m from his feet. Everything standing there is cut close to the ground:
// tall grass and wildflowers leave stubble 3-6 cm high, the wheat a stubble of 5-8 cm, the
// corn its stalk bases. Like a real scythe, each stroke lays what it cut in a swath at the
// left end of the stroke.

struct MowWorlds {
    World* base;      // the farm
    World* draw;      // the copy that is drawn (with the wind)
    WindModel* wind;
    CornField* corn;
};

struct MowResult {
    int grass = 0, wheat = 0, corn = 0; // brick columns cut
    struct Cut {
        Vec3 at;     // centre of the column, on the ground
        int kind;    // 0 grass, 1 wheat, 2 corn
    };
    std::vector<Cut> cuts;
};

inline constexpr float kMowInner = 7.6f, kMowOuter = 12.0f; // bricks from the feet

// Cuts what the blade passes over while the stroke turns from turn0 to turn1 (see ScythePose),
// for a farmer at (x, z) facing yaw.
MowResult mow(MowWorlds& w, float x, float z, float yaw, float turn0, float turn1);

// Lays a swath of cut grass at the left end of a stroke (turn = where the stroke ended).
void lay_swath(MowWorlds& w, float x, float z, float yaw, float turn);
