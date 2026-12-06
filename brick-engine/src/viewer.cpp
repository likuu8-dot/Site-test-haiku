// Interactive viewer for the voxel farm: walk it in first person, mow with a scythe, go into
// the house, sleep, and drive the combine harvester and the tractor.
//
// Modes (switch with Tab):
//   Play (default)   On foot, in first person: the mouse looks, W/S forward and back, A/D step
//                    sideways, Shift runs, Space jumps. The left mouse button mows with the
//                    scythe (hold it to keep mowing), G puts the scythe away or takes it out.
//                    E opens / closes the front door of the house; next to a bed in the evening
//                    (from 20:00) it goes to sleep until 7:00 the next morning.
//                    F gets into the combine or the tractor when it is near, and out again.
//                    In a vehicle: W/S throttle and reverse, A/D steer, Space brakes, the mouse
//                    orbits the camera, C switches vehicle. Combine: E starts / stops the header
//                    and the threshing, U swings the unloading auger out / back.
//   Fly              W/A/S/D move relative to the view, Space/Shift up and down,
//                    mouse looks around.
// Both modes:  N = one hour later, L = headlights, V = calm / breeze / strong wind,
//              H = house lamps on / off (they come on by themselves in the evening),
//              Ctrl = faster in fly mode, Esc = release/capture mouse, Q = quit.
// Time runs one game minute per second: a day lasts 24 minutes.
// The image refines while the camera and the scene stay still. In the wind it keeps
// a moving average of the last frames instead, so the swaying foliage stays smooth.

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "character.h"
#include "combine.h"
#include "corn.h"
#include "crops.h"
#include "farm.h"
#include "house.h"
#include "hud.h"
#include "meadow.h"
#include "mow.h"
#include "object.h"
#include "player.h"
#include "raycast.h"
#include "renderer.h"
#include "scythe.h"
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

namespace {

constexpr float kFirstPersonFov = 68.0f;
constexpr float kMinutesPerSecond = 1.0f;  // game time: one minute per real second
constexpr float kSleepTime = 4.6f;          // seconds the screen is dark while sleeping
constexpr float kWakeHour = 7.0f;

std::string clock_text(int day, float hour) {
    const int minutes = int(hour * 60.0f) % (24 * 60);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "ZIUA %d   %02d:%02d", day, minutes / 60, minutes % 60);
    return buf;
}

bool evening(float hour) { return hour >= 20.0f || hour < 5.0f; }
bool lamps_time(float hour) { return hour >= 19.6f || hour < 6.2f; }

// Distance in the ground plane from a point to a rectangle.
float rect_distance(float x, float z, const HouseBed& b) {
    const float dx = std::max({b.x0 - x, 0.0f, x - b.x1}), dz = std::max({b.z0 - z, 0.0f, z - b.z1});
    return std::hypot(dx, dz);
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
    // wind. Vehicles, the house, the door, the farmer and his scythe are objects traced in
    // their own space. The wheat plants are micro-voxels, rebuilt while the wind blows.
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
    const MicroModel door_model = make_house_door();
    const Vec3 door_hinge = house.origin + kDoorHinge;
    ModelObject door_object(door_model, door_hinge, 0.0f);
    float door_angle = 0.0f, door_target = 0.0f;
    const std::vector<HouseBed> beds = house_beds(house);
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

    // The farmer starts on foot outside his front door, with the scythe, in the afternoon.
    Player player;
    player.x = house.origin.x - 12.0f;
    player.z = door_hinge.z + kDoorWidth * 0.5f;
    player.y = 1.0f;
    player.yaw = 1.5708f;      // facing east, towards the door
    player.pitch = -0.12f;
    player.eye_y = player.y + kEyeHeight;
    bool on_foot = true;
    Walker walker;             // his whole body, seen from the fly camera
    CharacterObject person(character_model);
    ScytheGrips grips;
    const MicroModel scythe_model = make_scythe(grips);
    HeldScythe held(scythe_model, grips, character_model);
    bool scythe_out = true;
    float swing_t = -1.0f;
    bool mouse_down = false, swing_request = false;
    MowResult stroke;          // what the current stroke has cut so far
    float mowed_m2 = 0.0f;
    ScytheEffects effects;

    float hour = 16.0f;
    int day = 1;
    float sleep_t = -1.0f;
    std::string message;
    float message_timer = 0.0f;
    const auto say = [&](const std::string& m) {
        message = m;
        message_timer = 4.0f;
    };
    float help_timer = 30.0f;

    const CropFields crops; // pumpkins, strawberries and cucumbers
    WindModel wind = make_wind_model(base);
    int wind_level = 1;
    float wind_time = 0.0f;
    float wheat_timer = 0.0f;
    TractorObject tractor_object(tractor_model);
    tractor_object.set(tractor);
    World draw = base;
    const auto scene_objects = [&]() -> std::vector<const RayObject*> {
        return {&house_object, &door_object, &bin_a, &bin_b, &leg, &tractor_object, &combine_object, &person, &held, &crops};
    };
    draw.objects = scene_objects();
    MowWorlds mow_worlds{&base, &draw, &wind, &corn};

    enum class Mode { Drive, Fly };
    Mode mode = Mode::Drive;
    bool headlights_on = false;
    bool lamps_flipped = false;  // H: the opposite of what the time of day would choose
    bool lamps_were_on = false;
    const std::vector<SpotLight> lamps = house_lights(house);
    bool lighting_changed = false;
    float orbit = 0.0f;
    FlyCamera fly;
    fly.position = Vec3{520.0f, 40.0f, 120.0f};
    look_at(fly, Vec3{560.0f, 10.0f, 160.0f});
    bool toggle_run = false, toggle_unload = false, toggle_foot = false, interact = false, wind_changed = false;

    RenderSettings settings;
    settings.width = width;
    settings.height = height;
    settings.spp = 1; // one sample per frame, accumulated over time

    Accumulator acc;
    acc.reset(width, height);
    std::vector<uint8_t> rgb(size_t(width) * size_t(height) * 3, 0), display;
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
        const bool first_person = mode == Mode::Drive && on_foot;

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
                                lamps_flipped = !lamps_flipped;
                                break;
                            case SDLK_n:
                                hour += 1.0f;
                                if (hour >= 24.0f) {
                                    hour -= 24.0f;
                                    ++day;
                                }
                                lighting_changed = true;
                                break;
                            case SDLK_c:
                                if (!on_foot) driving_combine = !driving_combine;
                                break;
                            case SDLK_f:
                                toggle_foot = true;
                                break;
                            case SDLK_e:
                                if (on_foot) interact = true;
                                else toggle_run = true;
                                break;
                            case SDLK_g:
                                if (on_foot && swing_t < 0.0f) {
                                    scythe_out = !scythe_out;
                                    say(scythe_out ? "AI LUAT COASA" : "AI PUS COASA DEOPARTE");
                                }
                                break;
                            case SDLK_u:
                                toggle_unload = true;
                                break;
                            case SDLK_v:
                                wind_level = (wind_level + 1) % 3;
                                wind_changed = true;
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
                    } else if (e.button.button == SDL_BUTTON_LEFT) {
                        mouse_down = true;
                        swing_request = true;
                    }
                    break;
                case SDL_MOUSEBUTTONUP:
                    if (e.button.button == SDL_BUTTON_LEFT) mouse_down = false;
                    break;
                case SDL_MOUSEMOTION:
                    if (captured && sleep_t < 0.0f) {
                        if (first_person) {
                            player.yaw -= float(e.motion.xrel) * kMouseSensitivity;
                            player.pitch = std::clamp(player.pitch - float(e.motion.yrel) * kMouseSensitivity, -1.45f, 1.45f);
                        } else if (mode == Mode::Drive) {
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

        // The clock.
        if (sleep_t < 0.0f) {
            hour += dt * kMinutesPerSecond / 60.0f;
            if (hour >= 24.0f) {
                hour -= 24.0f;
                ++day;
            }
        }
        message_timer = std::max(0.0f, message_timer - dt);
        help_timer = std::max(0.0f, help_timer - dt);

        const Uint8* keys = SDL_GetKeyboardState(nullptr);
        bool world_changed = lighting_changed;
        bool tractor_moved = false;
        bool held_moved = false;
        lighting_changed = false;
        Camera cam;
        std::string prompt;

        // The door swings towards where it was sent, unless someone stands in its way.
        Collider collider;
        collider.world = &base;
        collider.house = &house;
        collider.obstacles = vehicle_obstacles(combine, tractor);
        const auto set_door = [&](float angle) {
            collider.door_on = true;
            collider.door_ax = door_hinge.x;
            collider.door_az = door_hinge.z;
            collider.door_bx = door_hinge.x + std::sin(angle) * kDoorWidth;
            collider.door_bz = door_hinge.z + std::cos(angle) * kDoorWidth;
        };
        set_door(door_angle);
        if (door_angle != door_target) {
            const float step = 2.2f * dt;
            const float next = door_angle + std::clamp(door_target - door_angle, -step, step);
            set_door(next);
            if (on_foot && player_blocked(collider, player.x, player.y, player.z)) {
                set_door(door_angle); // he is in the way
            } else {
                door_angle = next;
                door_object.set_pose(door_hinge, door_angle);
                world_changed = true;
            }
        }

        if (mode == Mode::Drive) {
            TractorControls controls;
            controls.throttle = (keys[SDL_SCANCODE_W] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_S] ? 1.0f : 0.0f);
            controls.steer = (keys[SDL_SCANCODE_D] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_A] ? 1.0f : 0.0f);
            controls.brake = keys[SDL_SCANCODE_SPACE] != 0;

            if (toggle_foot && sleep_t < 0.0f) {
                tractor_moved = true;
                if (on_foot) {
                    // Get into the combine (its ladder is on the left of the cab) or the tractor,
                    // whichever is within 5 m.
                    const Frame fc(combine.pose.yaw);
                    const Vec3 ladder = Vec3{combine.pose.x, 0.0f, combine.pose.z} + fc.side * 18.0f + fc.fwd * 12.0f;
                    const float dc = std::hypot(player.x - ladder.x, player.z - ladder.z);
                    const float dt_ = std::hypot(player.x - tractor.pose.x, player.z - tractor.pose.z) - 12.0f;
                    if (std::min(dc, dt_) < 40.0f && player.y < 3.0f) {
                        driving_combine = dc <= dt_;
                        on_foot = false;
                        swing_t = -1.0f;
                        orbit = 0.0f;
                    } else {
                        say("NICIUN VEHICUL LA MAI PUTIN DE 5 M");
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
                        if (!player_blocked(collider, p.x, 1.0f, p.z)) {
                            player = Player{};
                            player.x = p.x;
                            player.z = p.z;
                            player.y = 1.0f;
                            player.eye_y = player.y + kEyeHeight;
                            player.yaw = yaw;
                            on_foot = true;
                            combine.speed = 0.0f;
                            tractor.speed = 0.0f;
                            break;
                        }
                    }
                    if (!on_foot) say("NU E LOC SA COBORI AICI");
                }
            }

            if (on_foot) {
                // Things to use: the door and the beds.
                const float door_cx = door_hinge.x + std::sin(door_angle) * kDoorWidth * 0.5f;
                const float door_cz = door_hinge.z + std::cos(door_angle) * kDoorWidth * 0.5f;
                const bool near_door = std::hypot(player.x - door_cx, player.z - door_cz) < 15.0f &&
                                       player.y < door_hinge.y + 4.0f;
                int near_bed = -1;
                for (size_t i = 0; i < beds.size(); ++i)
                    if (rect_distance(player.x, player.z, beds[i]) < 9.0f && player.y < house.origin.y + 6.0f)
                        near_bed = int(i);
                if (sleep_t < 0.0f) {
                    if (near_door)
                        prompt = door_target > 0.0f ? "E - INCHIDE USA" : "E - DESCHIDE USA";
                    else if (near_bed >= 0)
                        prompt = evening(hour) ? "E - DORMI" : "PATUL (POTI DORMI SEARA, DUPA 20:00)";
                }
                if (interact && sleep_t < 0.0f) {
                    if (near_door) {
                        door_target = door_target > 0.0f ? 0.0f : 1.5f;
                    } else if (near_bed >= 0) {
                        if (evening(hour)) {
                            sleep_t = 0.0f;
                            swing_t = -1.0f;
                        } else {
                            say("INCA NU E SEARA. POTI DORMI DUPA 20:00");
                        }
                    }
                }

                PlayerControls pc;
                if (sleep_t < 0.0f) {
                    pc.forward = (keys[SDL_SCANCODE_W] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_S] ? 1.0f : 0.0f);
                    pc.strafe = (keys[SDL_SCANCODE_D] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_A] ? 1.0f : 0.0f);
                    pc.run = keys[SDL_SCANCODE_LSHIFT] != 0;
                    pc.jump = keys[SDL_SCANCODE_SPACE] != 0;
                }
                tractor_moved = step_player(player, collider, pc, dt) || tractor_moved;

                // Sleep: the eyes close, the night passes, and he wakes at seven.
                if (sleep_t >= 0.0f) {
                    const float before = sleep_t;
                    sleep_t += dt;
                    if (before < kSleepTime * 0.5f && sleep_t >= kSleepTime * 0.5f) {
                        if (hour >= 12.0f) ++day;
                        hour = kWakeHour;
                        lighting_changed = true;
                    }
                    if (sleep_t >= kSleepTime) {
                        sleep_t = -1.0f;
                        say("BUNA DIMINEATA! ZIUA " + std::to_string(day));
                    }
                }

                // The scythe: a stroke starts with a click and repeats while the button is held.
                if (scythe_out && sleep_t < 0.0f && swing_t < 0.0f && (swing_request || mouse_down)) {
                    swing_t = 0.0f;
                    stroke = MowResult{};
                }
                if (swing_t >= 0.0f) {
                    const float t0 = swing_t;
                    swing_t += dt;
                    const float t1 = std::min(swing_t, kSwingTime);
                    // The blade, a few times per frame so the trail and the cut follow it smoothly.
                    const int sub = 4;
                    for (int k = 1; k <= sub; ++k) {
                        const float ta = t0 + (t1 - t0) * float(k - 1) / float(sub);
                        const float tb = t0 + (t1 - t0) * float(k) / float(sub);
                        const ScythePose pa = scythe_pose(ta), pb = scythe_pose(tb);
                        if (pb.cutting || pa.cutting) {
                            Vec3 heel, tip;
                            blade_line(pb, heel, tip);
                            effects.add_blade(held.to_world(heel), held.to_world(tip));
                            const float from = pa.cutting ? pa.turn : -0.95f, to = pb.cutting ? pb.turn : 1.0f;
                            const MowResult r = mow(mow_worlds, player.x, player.z, player.yaw, from, to);
                            const Frame pf(player.yaw);
                            const Vec3 toss = normalize(pf.side + pf.fwd * 0.4f);
                            static const Vec3 colours[3] = {{0.22f, 0.42f, 0.09f}, {0.78f, 0.64f, 0.30f}, {0.55f, 0.50f, 0.28f}};
                            for (const MowResult::Cut& c : r.cuts) effects.add_clippings(c.at, toss, 3, colours[c.kind]);
                            stroke.grass += r.grass;
                            stroke.wheat += r.wheat;
                            stroke.corn += r.corn;
                            mowed_m2 += float(r.grass + r.wheat + r.corn) / (kBricksPerMeter * kBricksPerMeter);
                            if (r.wheat > 0 && wind_strengths[wind_level] == 0.0f) build_wheat(wheat, wind_time, 0.0f);
                            if (pa.cutting && !pb.cutting && stroke.grass + stroke.wheat > 0)
                                lay_swath(mow_worlds, player.x, player.z, player.yaw, 1.0f);
                        }
                    }
                    held_moved = true;
                    if (swing_t >= kSwingTime) swing_t = -1.0f;
                }
                swing_request = false;

                const Vec3 eye = player_eye(player);
                cam.position = eye;
                cam.target = eye + player_look(player);
                cam.fov_deg = kFirstPersonFov;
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
            swing_request = false;
        }

        toggle_run = toggle_unload = toggle_foot = interact = swing_request = false;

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
        } else if (wind_changed) {
            draw = base;   // calm again: everything back in its place
            reset_wind(wind);
            build_wheat(wheat, wind_time, 0.0f);
        }
        wind_changed = false;
        draw.objects = scene_objects();
        tractor_object.set(tractor);
        combine_object.set(combine);

        // The farmer: in first person only his hands and the scythe are drawn; from the fly
        // camera the whole body stands there (without the scythe).
        walker.x = player.x;
        walker.z = player.z;
        walker.y = player.y;
        walker.yaw = player.yaw;
        walker.speed = std::hypot(player.vx, player.vz);
        walker.phase = std::remainder(walker.phase + walker.speed * dt * 0.5f, 6.2831853f);
        walker.visible = on_foot && mode == Mode::Fly;
        person.set(walker);
        held.set(Vec3{player.x, player.y, player.z}, player.yaw, scythe_pose(swing_t), on_foot && mode == Mode::Drive && scythe_out && sleep_t < 0.0f);
        effects.update(dt);

        settings.wind_time = wind_time;
        settings.wind_strength = wind_strength;

        // Lights and time of day. Headlights follow the tractor, so they are set every frame.
        float exposure = 1.0f;
        settings.lighting = lighting_at(hour, &exposure);
        settings.exposure = exposure;
        settings.headlight_emission = headlights_on ? 6.0f : 0.0f;
        settings.spot_lights = headlights_on ? headlights(tractor.pose) : std::vector<SpotLight>{};
        if (headlights_on) {
            const std::vector<SpotLight> work = combine_lights(combine);
            settings.spot_lights.insert(settings.spot_lights.end(), work.begin(), work.end());
        }
        const bool lamps_on = lamps_time(hour) != lamps_flipped;
        if (lamps_on != lamps_were_on) world_changed = true;
        lamps_were_on = lamps_on;
        settings.lamp_emission = lamps_on ? 1.0f : 0.0f;
        if (lamps_on) settings.spot_lights.insert(settings.spot_lights.end(), lamps.begin(), lamps.end());

        // Any change to the camera or the scene restarts the progressive refinement. When only
        // the scythe moves, the last frames are kept a little: the blade blurs like in a photo.
        world_changed = world_changed || tractor_moved;
        const bool cam_changed = !have_last || !same_camera(cam, last_cam);
        if (world_changed || cam_changed || headlights_on) {
            acc.clear();
            last_cam = cam;
            have_last = true;
        } else if (held_moved) {
            acc.limit(2);
        } else if (wind_strength > 0.0f) {
            acc.limit(kWindHistory - 1); // this frame's sample makes kWindHistory
        } else {
            acc.limit(31);              // the sun moves slowly with the time of day
        }

        const bool asleep = sleep_t >= kSleepTime * 0.3f && sleep_t <= kSleepTime * 0.7f;
        if (acc.samples < kMaxSamples && !asleep) {
            const Uint64 t0 = SDL_GetPerformanceCounter();
            accumulate(draw, cam, settings, acc, 1);
            resolve(acc, settings, rgb);
            const Uint64 t1 = SDL_GetPerformanceCounter();
            sample_ms_acc += double(t1 - t0) / freq * 1000.0;
            ++samples_since_title;
        } else if (!effects.active() && message_timer <= 0.0f && sleep_t < 0.0f) {
            SDL_Delay(1); // fully refined and still: do not spin the CPU
        }

        // What is drawn over the image.
        display = rgb;
        Image img{display, width, height};
        if (mode == Mode::Drive) effects.draw(img, cam);
        if (sleep_t >= 0.0f) {
            const float t = sleep_t / kSleepTime;
            fade_to_black(img, t < 0.3f ? t / 0.3f : t > 0.7f ? (1.0f - t) / 0.3f : 1.0f);
        }
        const int s = std::max(1, (height + 120) / 240);
        const Vec3 white{1.0f, 1.0f, 1.0f}, gold{1.0f, 0.85f, 0.45f};
        {
            const std::string clock = clock_text(day, hour);
            shade_rect(img, 4 * s, 4 * s, 4 * s + text_width(clock, s) + 8 * s, 4 * s + 13 * s, 0.35f);
            draw_text(img, 8 * s, 7 * s, clock, s, white);
            if (mowed_m2 > 0.0f) {
                char buf[64];
                std::snprintf(buf, sizeof(buf), "COSIT: %.1f M2", mowed_m2);
                draw_text(img, 8 * s, 20 * s, buf, s, Vec3{0.75f, 1.0f, 0.6f});
            }
        }
        if (first_person && sleep_t < 0.0f) draw_crosshair(img);
        if (sleep_t >= 0.0f && sleep_t > kSleepTime * 0.25f && sleep_t < kSleepTime * 0.75f) {
            const std::string z = "Z Z Z . . .";
            draw_text(img, (width - text_width(z, 2 * s)) / 2, height / 2 - 7 * s, z, 2 * s, Vec3{0.7f, 0.75f, 1.0f});
        }
        const std::string& bottom = message_timer > 0.0f ? message : prompt;
        if (!bottom.empty()) {
            const int sc = s;
            const int tw = text_width(bottom, sc);
            const int x = (width - tw) / 2, y = height - (help_timer > 0.0f && first_person ? 40 : 18) * s;
            shade_rect(img, x - 6 * s, y - 4 * s, x + tw + 4 * s, y + 9 * sc, 0.4f);
            draw_text(img, x, y, bottom, sc, message_timer > 0.0f ? gold : white);
        }
        if (help_timer > 0.0f && first_person) {
            const std::string h1 = "WASD MERS  SHIFT ALERGI  SPATIU SARI  CLICK COSESTI  G COASA";
            const std::string h2 = "E USA / PAT  F VEHICUL  N +1 ORA  TAB ZBOR  ESC MOUSE  Q IESIRE";
            int hs = s;
            while (hs > 1 && text_width(h2, hs) > width - 16) --hs;
            draw_text(img, 8, height - 22 * hs, h1, hs, Vec3{0.9f, 0.9f, 0.9f});
            draw_text(img, 8, height - 11 * hs, h2, hs, Vec3{0.9f, 0.9f, 0.9f});
        }
        SDL_UpdateTexture(texture, nullptr, display.data(), width * 3);
        SDL_RenderClear(sdl_renderer);
        SDL_RenderCopy(sdl_renderer, texture, nullptr, nullptr);
        SDL_RenderPresent(sdl_renderer);

        // Window title, refreshed twice a second.
        title_timer += dt;
        if (title_timer >= 0.5) {
            const double avg_ms = samples_since_title > 0 ? sample_ms_acc / samples_since_title : 0.0;
            char title[400];
            if (mode == Mode::Drive && on_foot) {
                std::snprintf(title, sizeof(title), "Pe jos | %s | %.1f km/h | cosit %.1f m2 | %d/%d, %.0f ms",
                              clock_text(day, hour).c_str(), std::hypot(player.vx, player.vz) / kBricksPerMeter * 3.6f,
                              mowed_m2, acc.samples, kMaxSamples, avg_ms);
            } else if (mode == Mode::Drive && driving_combine) {
                std::snprintf(title, sizeof(title),
                              "Combina %s | buncar %.1f / %.1f m3 | siloz %.1f m3 | recoltat %.0f m2 | %.0f km/h%s%s"
                              " | E pornire, U descarcare, F cobori, C tractor, WASD, L lumini | %d/%d",
                              combine.running ? "PORNITA" : "oprita", combine.grain_m3, kTankM3, combine.stored_m3,
                              combine.harvested_m2, std::fabs(combine.speed) / kBricksPerMeter * 3.6f,
                              combine.message.empty() ? "" : " | ", combine.message.c_str(), acc.samples, kMaxSamples);
            } else {
                std::snprintf(title, sizeof(title),
                              "Brick Farm [%s, %s, %s%s] sample %d/%d, %.0f ms | Tab mode, F vehicul, L lights, N +1h, V wind, WASD, Esc, Q",
                              mode == Mode::Drive ? "tractor" : "fly", clock_text(day, hour).c_str(), wind_names[wind_level],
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
