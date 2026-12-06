#pragma once

#include "micromodel.h"
#include "vec3.h"
#include "world.h"

// Grain storage of a farm, after the corrugated steel bins common on grain farms:
//   two bins 9.1 m (30 ft) across, 9 rings of 1.12 m (eave at 10.3 m), a 30 degree roof with
//   ribs, a peak collar with a fill cap, roof vents, vertical stiffeners, a caged ladder up the
//   wall and roof steps to the peak, an inspection door and an aeration fan; about 640 m3 each.
//   A bucket elevator ("leg", 20 m) between them lifts the grain from a drive-over pit
//   (a grate in a concrete pad) and drops it through spouts into the top of the bins.
// Built from micro-voxels of 1.6 cm. Model space: y up from the ground, bricks.

inline const Vec3 kBinPos[2] = {{360.0f, 1.0f, 470.0f}, {360.0f, 1.0f, 570.0f}}; // centres, world
inline const Vec3 kLegPos{420.0f, 1.0f, 520.0f};                                  // elevator, world
inline const Vec3 kPitPos{444.0f, 1.0f, 520.0f};                                  // centre of the pit grate
inline constexpr float kPitHalf = 8.0f;                                           // the grate is 2 x 2 m
inline constexpr float kBinCapacityM3 = 640.0f;

struct SiloSite {
    MicroModel bin;   // centred on the bin axis
    MicroModel leg;   // centred on the elevator; the pit and the spouts are part of it
};

SiloSite make_silo_site();

// Marks the bins and the elevator as Blocker in the grid, so vehicles cannot drive into them.
void mark_silo_footprint(World& world);
