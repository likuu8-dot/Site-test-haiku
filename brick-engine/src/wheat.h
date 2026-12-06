#pragma once

#include "detail.h"
#include "world.h"

// Wheat field drawn with micro-voxels (1.6 cm), with sizes taken from real bread wheat:
//   rows 12.5 cm apart, plants 75-90 cm tall, ears 8.5-10 cm long with about 19 spikelets,
//   awns about 6 cm long and two dry leaves per plant. Real wheat has about 430 ears per m2,
//   a stem every 2 cm along the row; here there is one every 4.4 cm, and stems and ears are
//   one micro-voxel thick, which is thicker than real ones.
// The plants bend with the wind: the top moves most, and a bent plant gets a little lower.

inline constexpr int kFieldX0 = 120, kFieldX1 = 248; // plants grow in [x0, x1) x [z0, z1)
inline constexpr int kFieldZ0 = 440, kFieldZ1 = 600;
inline constexpr int kFieldMargin = 2;               // room to lean out of the field in a gust
inline constexpr int kWheatTop = 10;                  // the field volume is y = 1 .. kWheatTop - 1

// Marks the bricks the plants can reach as Wheat (ploughed soil stays below them).
void mark_wheat_volume(World& world);

// Fills grid with the plants, bent by the wind at the given time (strength 0 = still air).
// Sets up the grid on first use. threads = 0 uses every core.
void build_wheat(DetailGrid& grid, float time, float strength, int threads = 0);

// Mows the wheat of a brick column with the scythe: the plants there become stubble 5-8 cm
// high at the next build_wheat. Returns true if the column had standing wheat.
bool cut_wheat(int x, int z);
bool wheat_is_cut(int x, int z);
