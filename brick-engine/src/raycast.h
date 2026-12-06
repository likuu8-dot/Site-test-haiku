#pragma once

#include <cstdint>

#include "vec3.h"
#include "world.h"

struct Ray {
    Vec3 origin;
    Vec3 dir; // must be normalized, so t is a distance in brick units
};

struct Hit {
    bool hit = false;
    int x = 0, y = 0, z = 0;          // cell that was hit
    uint8_t material = Empty;
    float t = 0.0f;                   // distance along the ray
    Vec3 normal{0.0f, 0.0f, 0.0f};    // normal of the face that was entered
    int micro = -1;                   // micro-voxel inside the cell (x + 8 * (y + 8 * z)), -1 = whole brick
};

// Amanatides & Woo voxel traversal (DDA). Walks the grid cell by cell and
// returns the first non-empty brick within distance max_t. In Wheat bricks with
// micro-voxels it walks the 8x8x8 grid of the brick the same way.
Hit cast_ray(const World& world, const Ray& ray, float max_t);
