#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "vec3.h"
#include "world.h"

struct Camera {
    Vec3 position{0.0f, 10.0f, -20.0f};
    Vec3 target{24.0f, 0.0f, 24.0f};
    float fov_deg = 45.0f; // vertical field of view
};

struct RenderSettings {
    int width = 800;
    int height = 600;
    int ao_samples = 12;     // hemisphere rays per shaded pixel (0 disables AO)
    float ao_radius = 2.0f;  // in bricks: occluders further away are ignored
    float ao_strength = 0.8f;
    int threads = 0;         // 0 = hardware concurrency
};

// Renders one primary ray per pixel. Returns packed RGB, 3 bytes per pixel, top row first.
std::vector<uint8_t> render(const World& world, const Camera& camera, const RenderSettings& settings);

// Writes a binary PPM (P6) file. No external dependencies.
bool write_ppm(const std::string& path, int width, int height, const std::vector<uint8_t>& rgb);
