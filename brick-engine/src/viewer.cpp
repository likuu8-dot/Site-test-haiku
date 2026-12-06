// Interactive viewer: renders the brick world into an SDL2 window and lets you fly through it.
//
// Controls:
//   W/A/S/D      move (relative to where you look, flat)
//   Space/Shift  up / down
//   Ctrl         move faster
//   Mouse        look around (captured by default)
//   Esc          release / capture the mouse
//   Q            quit

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "renderer.h"
#include "world.h"

namespace {

constexpr float kFovDeg = 45.0f;
constexpr float kMoveSpeed = 8.0f;          // bricks per second (8 bricks = 20 cm)
constexpr float kMouseSensitivity = 0.0025f; // radians per pixel
constexpr float kMaxPitch = 1.5f;

// First-person camera. Yaw turns around the Y axis, pitch looks up or down.
// right() matches the renderer convention: right = cross(forward, up).
struct FlyCamera {
    Vec3 position{4.0f, 16.0f, -18.0f};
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

// Look at a target point by setting yaw and pitch.
void look_at(FlyCamera& cam, Vec3 target) {
    const Vec3 d = target - cam.position;
    const float horiz = std::sqrt(d.x * d.x + d.z * d.z);
    cam.yaw = std::atan2(d.x, d.z);
    cam.pitch = std::atan2(d.y, horiz);
}

} // namespace

int main(int argc, char** argv) {
    int width = 640;
    int height = 360;
    int max_frames = -1; // -1 = run until quit (the frame limit is for automated tests)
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

    SDL_Window* window = SDL_CreateWindow("Brick Engine", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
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

    const World world = make_demo_world();

    FlyCamera cam;
    cam.position = {4.0f, 16.0f, -18.0f};
    look_at(cam, {24.0f, 3.0f, 24.0f});

    RenderSettings settings;
    settings.width = width;
    settings.height = height;
    settings.ao_samples = 8; // fewer AO rays keeps the viewer responsive

    bool captured = true;
    SDL_SetRelativeMouseMode(SDL_TRUE);

    bool running = true;
    bool dirty = true; // camera changed, so the image must be re-rendered
    std::vector<uint8_t> rgb;

    const double freq = double(SDL_GetPerformanceFrequency());
    Uint64 last_tick = SDL_GetPerformanceCounter();
    double title_timer = 0.0;
    double render_ms_acc = 0.0;
    int renders_since_title = 0;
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
                        if (e.key.keysym.sym == SDLK_ESCAPE) {
                            captured = !captured;
                            SDL_SetRelativeMouseMode(captured ? SDL_TRUE : SDL_FALSE);
                        } else if (e.key.keysym.sym == SDLK_q) {
                            running = false;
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
                        cam.yaw -= float(e.motion.xrel) * kMouseSensitivity;
                        cam.pitch = std::clamp(cam.pitch - float(e.motion.yrel) * kMouseSensitivity,
                                               -kMaxPitch, kMaxPitch);
                        dirty = true;
                    }
                    break;
                default:
                    break;
            }
        }

        // Movement from the keyboard state.
        const Uint64 now = SDL_GetPerformanceCounter();
        const float dt = std::min(float(double(now - last_tick) / freq), 0.1f);
        last_tick = now;

        const Uint8* keys = SDL_GetKeyboardState(nullptr);
        const Vec3 fwd = cam.flat_forward();
        const Vec3 rgt = cam.right();
        const Vec3 up{0.0f, 1.0f, 0.0f};
        Vec3 move{0.0f, 0.0f, 0.0f};
        if (keys[SDL_SCANCODE_W]) move = move + fwd;
        if (keys[SDL_SCANCODE_S]) move = move - fwd;
        if (keys[SDL_SCANCODE_D]) move = move + rgt;
        if (keys[SDL_SCANCODE_A]) move = move - rgt;
        if (keys[SDL_SCANCODE_SPACE]) move = move + up;
        if (keys[SDL_SCANCODE_LSHIFT]) move = move - up;
        if (length(move) > 0.0f) {
            const float speed = kMoveSpeed * (keys[SDL_SCANCODE_LCTRL] ? 3.0f : 1.0f);
            cam.position = cam.position + normalize(move) * (speed * dt);
            dirty = true;
        }

        // Render only when something changed.
        if (dirty) {
            const Uint64 t0 = SDL_GetPerformanceCounter();
            rgb = render(world, cam.to_camera(kFovDeg), settings);
            const Uint64 t1 = SDL_GetPerformanceCounter();
            render_ms_acc += double(t1 - t0) / freq * 1000.0;
            ++renders_since_title;

            SDL_UpdateTexture(texture, nullptr, rgb.data(), width * 3);
            dirty = false;
        }

        SDL_RenderClear(sdl_renderer);
        SDL_RenderCopy(sdl_renderer, texture, nullptr, nullptr);
        SDL_RenderPresent(sdl_renderer);

        // Window title with timing, refreshed twice a second.
        title_timer += dt;
        if (title_timer >= 0.5) {
            const double avg_ms = renders_since_title > 0 ? render_ms_acc / renders_since_title : 0.0;
            char title[160];
            std::snprintf(title, sizeof(title), "Brick Engine - render %.1f ms (%d renders/s) | WASD, mouse, Esc, Q",
                          avg_ms, int(renders_since_title / title_timer));
            SDL_SetWindowTitle(window, title);
            title_timer = 0.0;
            render_ms_acc = 0.0;
            renders_since_title = 0;
        }

        if (!dirty) SDL_Delay(1); // idle: do not spin the CPU
    }

    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(sdl_renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
