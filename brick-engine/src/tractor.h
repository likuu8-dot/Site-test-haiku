#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "renderer.h"
#include "vec3.h"
#include "world.h"

// Small voxel model with its own grid. Model y = 0 is the bottom layer.
struct VoxelModel {
    int nx = 0, ny = 0, nz = 0;
    std::vector<uint8_t> cells;

    VoxelModel() = default;
    VoxelModel(int x, int y, int z)
        : nx(x), ny(y), nz(z), cells(size_t(x) * size_t(y) * size_t(z), uint8_t(Empty)) {}

    uint8_t get(int x, int y, int z) const {
        if (x < 0 || y < 0 || z < 0 || x >= nx || y >= ny || z >= nz) return Empty;
        return cells[(size_t(y) * size_t(nz) + size_t(z)) * size_t(nx) + size_t(x)];
    }
    void set(int x, int y, int z, uint8_t m) {
        if (x < 0 || y < 0 || z < 0 || x >= nx || y >= ny || z >= nz) return;
        cells[(size_t(y) * size_t(nz) + size_t(z)) * size_t(nx) + size_t(x)] = m;
    }
    void fill(int x0, int y0, int z0, int x1, int y1, int z1, uint8_t m) {
        for (int y = y0; y <= y1; ++y)
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x)
                    set(x, y, z, m);
    }
};

// Position on the ground (world units) and heading. Forward = (sin yaw, 0, cos yaw).
// Model +z is forward, model +x is the vehicle's right side.
struct Pose {
    float x = 0.0f;
    float z = 0.0f;
    float yaw = 0.0f;
};

struct Tractor {
    Pose pose;
    float speed = 0.0f; // bricks per second, negative = reverse
    float roll = 0.0f;  // distance rolled in bricks, drives the wheel spin
};

struct TractorControls {
    float throttle = 0.0f; // -1 (reverse) .. 1 (forward)
    float steer = 0.0f;    // -1 (left) .. 1 (right)
    bool brake = false;
};

// Body and wheels are separate voxel models: the wheels spin around their axle.
struct TractorModel {
    VoxelModel body;
    VoxelModel rear_wheel;
    VoxelModel front_wheel;
};

TractorModel make_tractor_model();

// Writes the body and the wheels into the world (use it on a copy of the static world).
void stamp_tractor(World& world, const TractorModel& model, const Tractor& tractor);

// True if any voxel of the tractor would overlap a solid world cell.
bool tractor_collides(const World& world, const TractorModel& model, const Pose& pose);

// Advances the tractor by dt seconds. Returns true if its pose or wheels changed.
bool step_tractor(Tractor& tractor, const World& world, const TractorModel& model,
                  const TractorControls& controls, float dt);

// Two headlights at the front of the tractor, pointing forward and slightly down.
std::vector<SpotLight> headlights(const Pose& pose);
