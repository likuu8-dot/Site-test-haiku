// Interactive viewer for the voxel farm, with a drivable combine harvester and a tractor.
//
// Modes (switch with Tab):
//   Drive (default)  W/S throttle and reverse, A/D steer, Space brakes,
//                    mouse orbits the camera around the vehicle.
//                    C switches between the combine and the tractor.
//                    F gets out and walks (W/S, A/D turn, Shift runs); F again next to
//                    the combine or the tractor gets in.
//                    Combine: E starts / stops the header and the threshing (it harvests the
//                    corn it drives through), U swings the unloading auger out / back; with
//                    the spout over the grate of the pit by the grain bins the tank empties.
//   Fly              W/A/S/D move relative to the view, Space/Shift up and down,
//                    mouse looks around.
// Both modes:  L = headlights, N = day / golden hour / dusk, V = calm / breeze / strong wind,
//              H = lights in the house,
//              Ctrl = faster in fly mode, Esc = release/capture mouse, Q = quit.
// The image refines while the camera and the scene stay still. In the wind it keeps
// a moving average of the last frames instead, so the swaying foliage stays smooth.

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "character.h"
#include "combine.h"
#include "corn.h"
#include "crops.h"
#include "farm.h"
#include "house.h"
#include "meadow.h"
#include "object.h"
#include "raycast.h"
#include "renderer.h"
#include "silo.h"
#include "tractor.h"
#include "wheat.h"
#include "wind.h"
#include "world.h"

namespace {

constexpr float kFovDeg = 45.0f;
constexpr float kFlySpeed = 40.0f;            // bricks per second (100 cm/s)
constexpr float kMouseSensitivity = 0.0025f;  // radians per pixel
constexpr float kMaxPitch = 1.5f;
constexpr int kMaxSamples = 256;              // progressive refinement limit
constexpr const char* time_names[] = {"day", "golden hour", "dusk"};
constexpr const char* wind_names[] = {"calm", "breeze", "strong wind"};
constexpr float wind_strengths[] = {0.0f, 1.0f, 1.8f};
constexpr int kWindHistory = 8;               // frames averaged while the foliage moves
constexpr float kWheatInterval = 1.0f / 15.0f; // the wheat is rebuilt 15 times a second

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

// Moves the camera in front of the first solid brick between the target and the camera,
// so trees and buildings do not block the view or put the camera inside a crown.
Vec3 pull_in(const World& world, Vec3 target, Vec3 position) {
    const Vec3 d = position - target;
    const float len = length(d);
    if (len <= 0.0f) return position;
    const Vec3 dir = d * (1.0f / len);
    const Hit h = cast_ray(world, Ray{target, dir}, len);
    if (!h.hit) return position;
    return target + dir * std::max(2.0f, h.t - 3.0f);
}

// Third-person camera behind a vehicle. orbit rotates it around the vehicle; size scales the
// distance (1 for the tractor, larger for the combine).
Camera follow_camera(const World& world, float x, float z, float yaw, float orbit, float size) {
    const float a = yaw + orbit;
    const Vec3 target{x, 16.0f * size, z};
    const Vec3 behind{-std::sin(a), 0.0f, -std::cos(a)};
    Camera c;
    c.target = target;
    c.position = pull_in(world, target, target + behind * (130.0f * size) + Vec3{0.0f, 55.0f * size, 0.0f});
    c.fov_deg = 50.0f;
    return c;
}

// Round obstacles for someone on foot: the vehicles are not in the grid.
std::vector<Obstacle> vehicle_obstacles(const Combine& c, const Tractor& t) {
    std::vector<Obstacle> out;
    const Frame fc(c.pose.yaw);
    for (const float z : {0.0f, -12.0f, -24.0f, -36.0f, -48.0f}) {
        const Vec3 p = Vec3{c.pose.x, 0.0f, c.pose.z} + fc.fwd * z;
        out.push_back({p.x, p.z, 15.0f});
    }
    for (const float x : {-18.0f, -6.0f, 6.0f, 18.0f}) { // the header
        const Vec3 p = Vec3{c.pose.x, 0.0f, c.pose.z} + fc.fwd * 33.0f + fc.side * x;
        out.push_back({p.x, p.z, 7.0f});
    }
    const Frame ft(t.pose.yaw);
    for (const float z : {-12.0f, 0.0f, 12.0f}) {
        const Vec3 p = Vec3{t.pose.x, 0.0f, t.pose.z} + ft.fwd * z;
        out.push_back({p.x, p.z, 10.0f});
    }
    return out;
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

    // Scene: the static farm and a copy of it that is drawn, with the foliage moved by the
    // wind. The tractor is not written into the grid: it is an object traced in its own space.
    // The wheat plants are micro-voxels, rebuilt every frame while the wind blows.
    DetailGrid wheat;
    build_wheat(wheat, 0.0f, 0.0f);
    World base = make_farm_world();
    base.detail = &wheat;
    CornField corn;      // the plants are tiles of micro-voxels; harvesting marks the columns cut
    base.corn = &corn;
    const Meadow meadow;
    base.meadow = &meadow;
    const House house = make_barn_house(kHouseOrigin);
    mark_house_footprint(base, house);
    const HouseObject house_object(house);
    const SiloSite silo = make_silo_site();
    mark_silo_footprint(base);
    const ModelObject bin_a(silo.bin, kBinPos[0]), bin_b(silo.bin, kBinPos[1]), leg(silo.leg, kLegPos);
    const TractorModel tractor_model = make_tractor_model();
    Tractor tractor;
    tractor.pose = Pose{330.0f, 360.0f, 1.5708f};   // in the yard, facing east
    const CombineModel combine_model = make_combine_model();
    Combine combine;
    combine.pose = CombinePose{480.0f, 600.0f, 1.5708f}; // on the drive by the bins, facing the corn
    CombineObject combine_object(combine_model);
    combine_object.set(combine);
    bool driving_combine = true;
    const CharacterModel character_model = make_character_model();
    Walker walker;
    walker.visible = false;
    bool on_foot = false;
    const char* foot_message = "";
    CharacterObject person(character_model);
    person.set(walker);
    const CropFields crops; // pumpkins, strawberries and cucumbers
    WindModel wind = make_wind_model(base);
    int wind_level = 1;
    float wind_time = 0.0f;
    float wheat_timer = 0.0f;
    TractorObject tractor_object(tractor_model);
    tractor_object.set(tractor);
    World draw = base;
    const auto scene_objects = [&]() -> std::vector<const RayObject*> {
        return {&house_object, &bin_a, &bin_b, &leg, &tractor_object, &combine_object, &person, &crops};
    };
    draw.objects = scene_objects();

    enum class Mode { Drive, Fly };
    Mode mode = Mode::Drive;
    bool headlights_on = false;
    bool house_lights_on = true;
    const std::vector<SpotLight> lamps = house_lights(house);
    TimeOfDay time_of_day = TimeOfDay::Day;
    bool lighting_changed = false;
    float orbit = 0.0f;
    FlyCamera fly;
    fly.position = Vec3{560.0f, 70.0f, 470.0f};
    look_at(fly, Vec3{450.0f, 20.0f, 560.0f});
    bool toggle_run = false, toggle_unload = false, toggle_foot = false;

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
                            case SDLK_l:
                                headlights_on = !headlights_on;
                                lighting_changed = true;
                                break;
                            case SDLK_h:
                                house_lights_on = !house_lights_on;
                                lighting_changed = true;
                                break;
                            case SDLK_n:
                                time_of_day = TimeOfDay((int(time_of_day) + 1) % 3);
                                lighting_changed = true;
                                break;
                            case SDLK_c:
                                if (!on_foot) driving_combine = !driving_combine;
                                break;
                            case SDLK_f:
                                toggle_foot = true;
                                break;
                            case SDLK_e:
                                toggle_run = true;
                                break;
                            case SDLK_u:
                                toggle_unload = true;
                                break;
                            case SDLK_v:
                                wind_level = (wind_level + 1) % 3;
                                lighting_changed = true;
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
        bool world_changed = lighting_changed;
        bool tractor_moved = false;
        lighting_changed = false;
        Camera cam;

        if (mode == Mode::Drive) {
            TractorControls controls;
            controls.throttle = (keys[SDL_SCANCODE_W] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_S] ? 1.0f : 0.0f);
            controls.steer = (keys[SDL_SCANCODE_D] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_A] ? 1.0f : 0.0f);
            controls.brake = keys[SDL_SCANCODE_SPACE] != 0;

            const std::vector<Obstacle> obstacles = vehicle_obstacles(combine, tractor);
            if (toggle_foot) {
                tractor_moved = true;
                if (on_foot) {
                    // Get into the combine (its ladder is on the left of the cab) or the tractor,
                    // whichever is within 5 m.
                    const Frame fc(combine.pose.yaw);
                    const Vec3 ladder = Vec3{combine.pose.x, 0.0f, combine.pose.z} + fc.side * 18.0f + fc.fwd * 12.0f;
                    const float dc = std::hypot(walker.x - ladder.x, walker.z - ladder.z);
                    const float dt_ = std::hypot(walker.x - tractor.pose.x, walker.z - tractor.pose.z) - 12.0f;
                    if (std::min(dc, dt_) < 40.0f) {
                        driving_combine = dc <= dt_;
                        on_foot = false;
                        walker.visible = false;
                        foot_message = "";
                    } else {
                        foot_message = "niciun vehicul la mai putin de 5 m";
                    }
                } else {
                    // Climb down on the left side of the vehicle (or the right, if that is blocked).
                    const float x = driving_combine ? combine.pose.x : tractor.pose.x;
                    const float z = driving_combine ? combine.pose.z : tractor.pose.z;
                    const float yaw = driving_combine ? combine.pose.yaw : tractor.pose.yaw;
                    const Frame f(yaw);
                    for (const float side : {1.0f, -1.0f}) {
                        const Vec3 p = Vec3{x, 0.0f, z} + f.side * (side * (driving_combine ? 21.0f : 14.0f)) +
                                       f.fwd * (driving_combine ? 6.0f : 0.0f);
                        if (!walker_blocked(base, obstacles, p.x, p.z)) {
                            walker = Walker{};
                            walker.x = p.x;
                            walker.z = p.z;
                            walker.yaw = yaw;
                            on_foot = true;
                            combine.speed = 0.0f;
                            tractor.speed = 0.0f;
                            foot_message = "";
                            break;
                        }
                    }
                    if (!on_foot) foot_message = "nu e loc sa cobori aici";
                }
            }

            if (on_foot) {
                WalkControls wc;
                wc.forward = controls.throttle;
                wc.turn = controls.steer;
                wc.run = keys[SDL_SCANCODE_LSHIFT] != 0;
                tractor_moved = step_walker(walker, base, obstacles, wc, dt) || tractor_moved;
                cam = follow_camera(base, walker.x, walker.z, walker.yaw, orbit, 0.45f);
            } else if (driving_combine) {
                CombineControls cc;
                cc.throttle = controls.throttle;
                cc.steer = controls.steer;
                cc.brake = controls.brake;
                cc.toggle_run = toggle_run;
                cc.toggle_unload = toggle_unload;
                tractor_moved = step_combine(combine, base, corn, combine_model, cc, dt) || tractor_moved;
                cam = follow_camera(base, combine.pose.x, combine.pose.z, combine.pose.yaw, orbit, 1.5f);
            } else {
                tractor_moved = step_tractor(tractor, base, tractor_model, controls, dt) || tractor_moved;
                cam = follow_camera(base, tractor.pose.x, tractor.pose.z, tractor.pose.yaw, orbit, 1.0f);
            }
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

        toggle_run = toggle_unload = toggle_foot = false;

        // Scene for this frame: foliage and wheat blown by the wind, and the tractor.
        const float wind_strength = wind_strengths[wind_level];
        if (wind_strength > 0.0f) {
            wind_time += dt;
            apply_wind(draw, wind, wind_time, wind_strength);
            wheat_timer += dt;
            if (wheat_timer >= kWheatInterval) {
                build_wheat(wheat, wind_time, wind_strength);
                wheat_timer = 0.0f;
            }
        } else if (world_changed) {
            draw = base;
            reset_wind(wind);
            build_wheat(wheat, wind_time, 0.0f);
        }
        draw.objects = scene_objects();
        tractor_object.set(tractor);
        combine_object.set(combine);
        person.set(walker);
        world_changed = world_changed || tractor_moved;
        settings.wind_time = wind_time;
        settings.wind_strength = wind_strength;

        // Lights and time of day. Headlights follow the tractor, so they are set every frame.
        settings.lighting = lighting_for(time_of_day);
        settings.headlight_emission = headlights_on ? 6.0f : 0.0f;
        settings.spot_lights = headlights_on ? headlights(tractor.pose) : std::vector<SpotLight>{};
        if (headlights_on) {
            const std::vector<SpotLight> work = combine_lights(combine);
            settings.spot_lights.insert(settings.spot_lights.end(), work.begin(), work.end());
        }
        settings.lamp_emission = house_lights_on ? 1.0f : 0.0f;
        if (house_lights_on) settings.spot_lights.insert(settings.spot_lights.end(), lamps.begin(), lamps.end());

        // Any change to the camera or the scene restarts the progressive refinement.
        const bool cam_changed = !have_last || !same_camera(cam, last_cam);
        if (world_changed || cam_changed || headlights_on) {
            acc.clear();
            last_cam = cam;
            have_last = true;
        } else if (wind_strength > 0.0f) {
            acc.limit(kWindHistory - 1); // this frame's sample makes kWindHistory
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
            char title[400];
            if (mode == Mode::Drive && on_foot) {
                std::snprintf(title, sizeof(title),
                              "Pe jos | %.1f km/h%s%s | W/S mers, A/D intoarcere, Shift alergare, F urci in vehicul | %d/%d",
                              std::fabs(walker.speed) / kBricksPerMeter * 3.6f, *foot_message ? " | " : "", foot_message,
                              acc.samples, kMaxSamples);
            } else if (mode == Mode::Drive && driving_combine) {
                std::snprintf(title, sizeof(title),
                              "Combina %s | buncar %.1f / %.1f m3 | siloz %.1f m3 | recoltat %.0f m2 | %.0f km/h%s%s"
                              " | E pornire, U descarcare, F cobori, C tractor, WASD, L lumini | %d/%d",
                              combine.running ? "PORNITA" : "oprita", combine.grain_m3, kTankM3, combine.stored_m3,
                              combine.harvested_m2, std::fabs(combine.speed) / kBricksPerMeter * 3.6f,
                              combine.message.empty() ? "" : " | ", combine.message.c_str(), acc.samples, kMaxSamples);
            } else {
                std::snprintf(title, sizeof(title),
                              "Brick Farm [%s, %s, %s%s] sample %d/%d, %.0f ms | Tab mode, C combina, F cobori, L lights, N time, V wind, WASD, Esc, Q",
                              mode == Mode::Drive ? "tractor" : "fly", time_names[int(time_of_day)], wind_names[wind_level],
                              headlights_on ? ", lights" : "", acc.samples, kMaxSamples, avg_ms);
            }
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
