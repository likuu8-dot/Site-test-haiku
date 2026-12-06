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

// Spot light with a cone, used for headlights. Intensity is in radiance units at 1 brick.
struct SpotLight {
    Vec3 position;
    Vec3 direction;                          // unit vector the light points to
    Vec3 intensity{900.0f, 800.0f, 600.0f};
    float cos_cone = 0.7f;                   // cosine of the cone half-angle; <= -1 shines all around
    float range = 1e9f;                      // no light beyond this distance (bricks)
    uint8_t pass = 0;                        // what its shadow rays go through (kPassGlass, ...)
};

// Light of a time of day: sun position and colour, sun disc size and sky colours.
struct Lighting {
    Vec3 sun_dir;                 // unit vector towards the sun
    Vec3 sun_color;               // sun irradiance
    float sun_cone = 0.009f;      // angular radius of the sun (radians): controls shadow softness
    Vec3 zenith;                  // sky colour straight up
    Vec3 horizon;                 // sky colour at the horizon
    Vec3 sky_average;             // average sky radiance, used for ambient light
};

enum class TimeOfDay { Day, GoldenHour, Dusk };
Lighting lighting_for(TimeOfDay t);
// Light at a time of day on a summer day (hour 0..24, sunrise 5:30, sunset 20:30), with the moon
// at night. exposure, if given, gets a brighter exposure for the night.
Lighting lighting_at(float hour, float* exposure = nullptr);

struct RenderSettings {
    int width = 800;
    int height = 600;
    int spp = 64;               // samples per pixel used by render()
    int threads = 0;            // 0 = hardware concurrency
    float fog_density = 0.00022f; // per brick, higher = thicker haze
    float exposure = 1.0f;
    Lighting lighting = lighting_for(TimeOfDay::Day);
    float headlight_emission = 0.0f; // glow of the Headlight voxels, 0 = off
    float lamp_emission = 0.0f;      // glow of the house lamps (bulbs and shades), 0 = off
    std::vector<SpotLight> spot_lights;
    float wind_time = 0.0f;      // seconds, drives the gusts that brighten the grass
    float wind_strength = 0.0f;  // 0 = calm
};

// Running sum of samples, so a still image can keep refining over several frames.
struct Accumulator {
    int width = 0;
    int height = 0;
    int samples = 0;          // samples per pixel accumulated so far
    std::vector<float> sum;   // linear RGB, 3 floats per pixel

    void reset(int w, int h) {
        width = w;
        height = h;
        samples = 0;
        sum.assign(size_t(w) * size_t(h) * 3, 0.0f);
    }
    void clear() {
        samples = 0;
        sum.assign(sum.size(), 0.0f);
    }
    // Keeps the weight of at most n samples, so older frames fade out (a moving average).
    // Used while the scene moves a little, such as foliage in the wind.
    void limit(int n) {
        if (samples <= n) return;
        const float k = float(n) / float(samples);
        for (float& v : sum) v *= k;
        samples = n;
    }
};

// Adds spp samples per pixel to the accumulator. Each sample uses one primary ray,
// soft sun shadows, spot lights, and one diffuse bounce (sky, terrain or nearby surfaces).
void accumulate(const World& world, const Camera& camera, const RenderSettings& settings,
                Accumulator& acc, int spp);

// Converts the accumulated average to packed 8-bit RGB (top row first), with tone mapping.
void resolve(const Accumulator& acc, const RenderSettings& settings, std::vector<uint8_t>& rgb);

// Convenience: render settings.spp samples per pixel into a fresh image.
std::vector<uint8_t> render(const World& world, const Camera& camera, const RenderSettings& settings);

// Writes a binary PPM (P6) file. No external dependencies.
bool write_ppm(const std::string& path, int width, int height, const std::vector<uint8_t>& rgb);
