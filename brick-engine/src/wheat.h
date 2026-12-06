#pragma once

#include "detail.h"
#include "world.h"

// Wheat field drawn with micro-voxels (3.1 mm), with sizes taken from real bread wheat:
//   rows 12.5 cm apart, a plant every 1.9 cm along the row (about 430 ears per m2),
//   plants 75-90 cm tall, ears 8.5-10 cm long and 1.2 cm wide with about 19 spikelets,
//   awns about 6 cm long, a stem of 3 mm and two dry leaves per plant.
// The plants bend with the wind: the top moves most, and a bent plant gets a little lower.

inline constexpr int kFieldX0 = 220, kFieldX1 = 360; // plants grow in [x0, x1) x [z0, z1)
inline constexpr int kFieldZ0 = 200, kFieldZ1 = 340;
inline constexpr int kFieldMargin = 10;              // room to lean out of the field in a gust
inline constexpr int kWheatTop = 41;                  // the field volume is y = 1 .. kWheatTop - 1

// Marks the bricks the plants can reach as Wheat (ploughed soil stays below them).
void mark_wheat_volume(World& world);

// Fills grid with the plants, bent by the wind at the given time (strength 0 = still air).
// Sets up the grid on first use. threads = 0 uses every core.
void build_wheat(DetailGrid& grid, float time, float strength, int threads = 0);
