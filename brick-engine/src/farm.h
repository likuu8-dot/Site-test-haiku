#pragma once

#include "world.h"

// Cozy voxel farm: 384 x 80 x 384 bricks (9.6 m x 2 m x 9.6 m at 2.5 cm per brick).
// Layer y = 0 is the ground (grass, dirt, water or sand).
World make_farm_world();
