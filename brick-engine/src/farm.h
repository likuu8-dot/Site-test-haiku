#pragma once

#include "world.h"

// The farm, at real size: 128 m x 16 m x 128 m (1024 x 128 x 1024 bricks of 12.5 cm).
// Layer y = 0 is the ground (grass, soil, gravel, water or sand).
//
// Layout (x east, z south, in bricks):
//   gravel road from the north edge to the yard   x 452..484, z 0..300
//   yard and the drive along the grain bins       x 300..500, z 300..420 and x 410..536, z 420..640
//   barn                                          x 150..270, z 170..330
//   barn house (house.h)                          x 560..624, z 60..220
//   two grain bins and the elevator (silo.h)      around x 360, z 470 and 570
//   wheat field (wheat.h)                         x 120..248, z 440..600
//   corn field (corn.h)                           x 536..984, z 420..932
//   pasture with a fence                          x 110..300, z 650..880
//   pond                                          around x 390, z 780
//   hay meadow, long grass for the scythe         x 492..552, z 174..246
inline constexpr int kWorldX = 1024, kWorldY = 128, kWorldZ = 1024;
inline constexpr int kHayX0 = 492, kHayX1 = 552, kHayZ0 = 174, kHayZ1 = 246;

World make_farm_world();
