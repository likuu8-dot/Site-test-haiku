#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "vec3.h"

// A voxel model made of micro-voxels, 8 per brick along each axis (3.1 mm), for objects that
// move, such as the tractor. It lives in its own space and is traced there: the ray is moved
// into the model's space instead of writing the model into the world grid. So it can be placed
// anywhere and turned by any angle, with no holes and no re-stamping.
//
// The model is built from shapes painted in order, then baked into micro-voxels.
class MicroModel {
public:
    static constexpr int kRes = 8;          // micro-voxels per brick
    static constexpr uint8_t kSkip = 0xff;  // a shape returns this where it does not cover the point

    MicroModel() = default;
    MicroModel(Vec3 lo, Vec3 hi);           // the model covers [lo, hi) in its own space, in bricks

    // Adds a shape inside the box [box_lo, box_hi]. material_at gets a point of model space
    // (bricks) and returns its material, or kSkip outside the shape. Later shapes paint over
    // earlier ones, and painting Empty carves.
    void paint(Vec3 box_lo, Vec3 box_hi, std::function<uint8_t(Vec3)> material_at);

    // Turns the shapes into micro-voxels. Call once, after the last paint().
    void bake();

    struct TraceHit {
        float t = 0.0f;
        Vec3 normal;                 // in model space
        uint8_t material = 0;
        int mx = 0, my = 0, mz = 0;  // micro-voxel that was hit
        bool crossed_glass = false;  // went through ClearGlass that it was allowed to pass
    };
    // Traces a ray given in model space. dir must be normalized. pass: materials to go
    // through (see passes() in raycast.h).
    bool trace(Vec3 origin, Vec3 dir, float max_t, TraceHit& hit, uint8_t pass = 0) const;

    // Material of the micro-voxel at a point of model space (bricks), Empty outside the model.
    uint8_t material_at(Vec3 p) const;

    // Centres of the bricks that hold anything, in model space (for collisions).
    std::vector<Vec3> occupied_brick_centres() const;

    Vec3 lo() const { return lo_; }
    Vec3 hi() const { return hi_; }

private:
    struct Shape {
        Vec3 lo, hi;
        std::function<uint8_t(Vec3)> material_at;
    };
    using Block = std::vector<uint8_t>; // kRes^3 materials, x fastest, then z, then y

    int brick_index(int x, int y, int z) const { return (y * nz_ + z) * nx_ + x; }
    bool trace_brick(const Block& b, const int c[3], Vec3 o, Vec3 dir, float t_in, float t_out, int axis,
                     uint8_t pass, TraceHit& hit) const;

    Vec3 lo_, hi_;
    int nx_ = 0, ny_ = 0, nz_ = 0;     // size in bricks
    std::vector<Shape> shapes_;
    std::vector<int> index_;            // per brick: block number, -1 = empty
    std::vector<Block> blocks_;
};
