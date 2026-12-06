// Interactive viewer for the voxel farm, with a drivable tractor.
//
// Modes (switch with Tab):
//   Drive (default)  W/S throttle and reverse, A/D steer, Space brakes,
//                    mouse orbits the camera around the tractor.
//   Fly              W/A/S/D move relative to the view, Space/Shift up and down,
//                    mouse looks around.
// Both modes:  Ctrl = faster in fly mode, Esc = release/capture mouse, Q = quit.
// The image refines while the camera and the tractor stay still.

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "farm.h"
#include "renderer.h"
#include "tractor.h"
#include "world.h"

namespace {

constexpr float kFovDeg = 45.0f;
constexpr float kFlySpeed = 40.0f;            // bricks per second (100 cm/s)
constexpr float kMouseSensitivity = 0.0025f;  // radians per pixel
constexpr float kMaxPitch = 1.5f;
constexpr int kMaxSamples = 256;              // progressive refinement limit

// Free camera. Yaw turns around the Y axis, pitch looks up or down.
// right() matches the renderer convention: right = cross(forward, up).
struct FlyCamera {
    Vec3 position{120.0f, 40.0f, 60.0f};
    float yaw = 0.0f;
    float pitch = 0.0f;

    Vec3 forward() const {
        return {std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)};
    }
    Vec3 flat_forward() const { return {std::sin(yaw), 0.0f, std::cos(yaw)}; }
    Vec3 right() const { return {-std::cos(yaw), 0.0f, std::sin(yaw)}; }

    Camera to_camera(float fov_deg) const {
        Camera c;
        c.position = position;
        c.target = position + forward();
        c.fov_deg = fov_deg;
        return c;
    }
};

void look_at(FlyCamera& cam, Vec3 target) {
    const Vec3 d = target - cam.position;
    const float horiz = std::sqrt(d.x * d.x + d.z * d.z);
    cam.yaw = std::atan2(d.x, d.z);
    cam.pitch = std::atan2(d.y, horiz);
}

// Third-person camera behind the tractor. orbit rotates it around the vehicle.
Camera follow_camera(const Tractor& t, float orbit) {
    const float a = t.pose.yaw + orbit;
    const Vec3 target{t.pose.x, 16.0f, t.pose.z};
    const Vec3 behind{-std::sin(a), 0.0f, -std::cos(a)};
    Camera c;
    c.target = target;
    c.position = target + behind * 130.0f + Vec3{0.0f, 55.0f, 0.0f};
    c.fov_deg = 50.0f;
    return c;
}

bool same_camera(const Camera& a, const Camera& b) {
    return a.position.x == b.position.x && a.position.y == b.position.y && a.position.z == b.position.z &&
           a.target.x == b.target.x && a.target.y == b.target.y && a.target.z == b.target.z &&
           a.fov_deg == b.fov_deg;
}

} // namespace

int main(int argc, char** argv) {
    int width = 640;
    int height = 360;
    int max_frames = -1; // -1 = run until quit (the limit is for automated tests)
    if (argc > 1) width = std::atoi(argv[1]);
    if (argc > 2) height = std::atoi(argv[2]);
    if (argc > 3) max_frames = std::atoi(argv[3]);
    if (width <= 0 || height <= 0) {
        std::fprintf(stderr, "Usage: brick_viewer [width] [height] [max_frames]\n");
        return 1;
    }

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window* window = SDL_CreateWindow("Brick Farm", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                          width, height, SDL_WINDOW_SHOWN);
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_Renderer* sdl_renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
    if (!sdl_renderer) sdl_renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (!sdl_renderer) {
        std::fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    SDL_Texture* texture = SDL_CreateTexture(sdl_renderer, SDL_PIXELFORMAT_RGB24,
                                             SDL_TEXTUREACCESS_STREAMING, width, height);
    if (!texture) {
        std::fprintf(stderr, "SDL_CreateTexture failed: %s\n", SDL_GetError());
        SDL_DestroyRenderer(sdl_renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    // Scene: the static farm, plus a copy with the tractor stamped in.
    const World base = make_farm_world();
    const VoxelModel tractor_model = make_tractor();
    Tractor tractor;
    tractor.pose = Pose{170.0f, 230.0f, 0.0f};
    World draw = base;
    stamp_model(draw, tractor_model, tractor.pose);

    enum class Mode { Drive, Fly };
    Mode mode = Mode::Drive;
    float orbit = 0.0f;
    FlyCamera fly;
    look_at(fly, Vec3{170.0f, 10.0f, 230.0f});

    RenderSettings settings;
    settings.width = width;
    settings.height = height;
    settings.spp = 1; // one sample per frame, accumulated over time

    Accumulator acc;
    acc.reset(width, height);
    std::vector<uint8_t> rgb;
    Camera last_cam;
    bool have_last = false;

    bool captured = true;
    SDL_SetRelativeMouseMode(SDL_TRUE);

    bool running = true;
    const double freq = double(SDL_GetPerformanceFrequency());
    Uint64 last_tick = SDL_GetPerformanceCounter();
    double title_timer = 0.0;
    double sample_ms_acc = 0.0;
    int samples_since_title = 0;
    int frame = 0;

    while (running) {
        if (max_frames >= 0 && frame >= max_frames) break;
        ++frame;

        // Input events.
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
                case SDL_QUIT:
                    running = false;
                    break;
                case SDL_KEYDOWN:
                    if (e.key.repeat == 0) {
                        switch (e.key.keysym.sym) {
                            case SDLK_ESCAPE:
                                captured = !captured;
                                SDL_SetRelativeMouseMode(captured ? SDL_TRUE : SDL_FALSE);
                                break;
                            case SDLK_q:
                                running = false;
                                break;
                            case SDLK_TAB:
                                mode = mode == Mode::Drive ? Mode::Fly : Mode::Drive;
                                break;
                            default:
                                break;
                        }
                    }
                    break;
                case SDL_MOUSEBUTTONDOWN:
                    if (!captured) {
                        captured = true;
                        SDL_SetRelativeMouseMode(SDL_TRUE);
                    }
                    break;
                case SDL_MOUSEMOTION:
                    if (captured) {
                        if (mode == Mode::Drive) {
                            orbit -= float(e.motion.xrel) * kMouseSensitivity;
                        } else {
                            fly.yaw -= float(e.motion.xrel) * kMouseSensitivity;
                            fly.pitch = std::clamp(fly.pitch - float(e.motion.yrel) * kMouseSensitivity,
                                                   -kMaxPitch, kMaxPitch);
                        }
                    }
                    break;
                default:
                    break;
            }
        }

        const Uint64 now = SDL_GetPerformanceCounter();
        const float dt = std::min(float(double(now - last_tick) / freq), 0.1f);
        last_tick = now;

        const Uint8* keys = SDL_GetKeyboardState(nullptr);
        bool world_changed = false;
        Camera cam;

        if (mode == Mode::Drive) {
            TractorControls controls;
            controls.throttle = (keys[SDL_SCANCODE_W] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_S] ? 1.0f : 0.0f);
            controls.steer = (keys[SDL_SCANCODE_D] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_A] ? 1.0f : 0.0f);
            controls.brake = keys[SDL_SCANCODE_SPACE] != 0;

            if (step_tractor(tractor, base, tractor_model, controls, dt)) {
                draw = base;
                stamp_model(draw, tractor_model, tractor.pose);
                world_changed = true;
            }
            cam = follow_camera(tractor, orbit);
        } else {
            const Vec3 fwd = fly.flat_forward();
            const Vec3 rgt = fly.right();
            const Vec3 up{0.0f, 1.0f, 0.0f};
            Vec3 move{0.0f, 0.0f, 0.0f};
            if (keys[SDL_SCANCODE_W]) move = move + fwd;
            if (keys[SDL_SCANCODE_S]) move = move - fwd;
            if (keys[SDL_SCANCODE_D]) move = move + rgt;
            if (keys[SDL_SCANCODE_A]) move = move - rgt;
            if (keys[SDL_SCANCODE_SPACE]) move = move + up;
            if (keys[SDL_SCANCODE_LSHIFT]) move = move - up;
            if (length(move) > 0.0f) {
                const float speed = kFlySpeed * (keys[SDL_SCANCODE_LCTRL] ? 3.0f : 1.0f);
                fly.position = fly.position + normalize(move) * (speed * dt);
            }
            cam = fly.to_camera(kFovDeg);
        }

        // Any change to the camera or the scene restarts the progressive refinement.
        const bool cam_changed = !have_last || !same_camera(cam, last_cam);
        if (world_changed || cam_changed) {
            acc.clear();
            last_cam = cam;
            have_last = true;
        }

        if (acc.samples < kMaxSamples) {
            const Uint64 t0 = SDL_GetPerformanceCounter();
            accumulate(draw, cam, settings, acc, 1);
            resolve(acc, settings, rgb);
            const Uint64 t1 = SDL_GetPerformanceCounter();
            sample_ms_acc += double(t1 - t0) / freq * 1000.0;
            ++samples_since_title;
            SDL_UpdateTexture(texture, nullptr, rgb.data(), width * 3);
        } else {
            SDL_Delay(1); // fully refined and still: do not spin the CPU
        }

        SDL_RenderClear(sdl_renderer);
        SDL_RenderCopy(sdl_renderer, texture, nullptr, nullptr);
        SDL_RenderPresent(sdl_renderer);

        // Window title, refreshed twice a second.
        title_timer += dt;
        if (title_timer >= 0.5) {
            const double avg_ms = samples_since_title > 0 ? sample_ms_acc / samples_since_title : 0.0;
            char title[200];
            std::snprintf(title, sizeof(title),
                          "Brick Farm [%s] sample %d/%d, %.0f ms/sample | Tab mode, WASD, mouse, Esc, Q",
                          mode == Mode::Drive ? "drive" : "fly", acc.samples, kMaxSamples, avg_ms);
            SDL_SetWindowTitle(window, title);
            title_timer = 0.0;
            sample_ms_acc = 0.0;
            samples_since_title = 0;
        }
    }

    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(sdl_renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
