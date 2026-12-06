#pragma once

#include <cstdint>

#include "vec3.h"
#include "world.h"

// What a ray may pass through. Shadow and bounce rays pass windows; shadow rays of the
// house lamps also pass the bulbs and shades they shine from.
inline constexpr uint8_t kPassGlass = 1;
inline constexpr uint8_t kPassLamps = 2;

struct Ray {
    Vec3 origin;
    Vec3 dir;          // must be normalized, so t is a distance in brick units
    uint8_t pass = 0;  // kPassGlass | kPassLamps
};

// True if a ray with these pass flags goes through material m.
inline bool passes(uint8_t pass, uint8_t m) {
    return ((pass & kPassGlass) && m == ClearGlass) || ((pass & kPassLamps) && (m == LampGlow || m == LampShade));
}

struct Hit {
    bool hit = false;
    int x = 0, y = 0, z = 0;          // cell that was hit
    uint8_t material = Empty;
    float t = 0.0f;                   // distance along the ray
    Vec3 normal{0.0f, 0.0f, 0.0f};    // normal of the face that was entered
    bool crossed_glass = false;       // the ray went through window glass on its way
    int micro = -1;                   // micro-voxel inside the cell (x + 8 * (y + 8 * z)), -1 = whole brick
};

// Something drawn on top of the grid and traced in its own space, such as a vehicle.
// trace() fills hit and returns true if the object is hit closer than max_t. Either way it
// sets hit.crossed_glass if the ray went through the object's window glass before max_t.
class RayObject {
public:
    virtual ~RayObject() = default;
    virtual bool trace(const Ray& ray, float max_t, Hit& hit) const = 0;
};

// Amanatides & Woo voxel traversal (DDA). Walks the grid cell by cell and
// returns the first non-empty brick within distance max_t. In Wheat bricks with
// micro-voxels it walks the 8x8x8 grid of the brick the same way. If the world has an
// objects (world.objects), the nearest hit is returned. Blocker bricks are never hit.
Hit cast_ray(const World& world, const Ray& ray, float max_t);
