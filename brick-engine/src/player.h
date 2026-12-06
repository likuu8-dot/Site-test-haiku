#pragma once

#include <vector>

#include "character.h"
#include "house.h"
#include "world.h"

// The farmer seen in first person: a body 1.80 m tall (eyes at 1.68 m) and 50 cm wide that
// walks on the ground, up steps and stairs (a step of up to 35 cm), falls when there is
// nothing under the feet and can jump about 40 cm. Inside the house it collides with the
// micro-voxels of the walls, the furniture and the stairs; the entrance door is a segment
// that turns with the door leaf.

struct Player {
    float x = 0.0f, y = 1.0f, z = 0.0f; // feet, world bricks
    float yaw = 0.0f;                    // forward = (sin yaw, 0, cos yaw)
    float pitch = 0.0f;                  // looking up (> 0) or down
    float vx = 0.0f, vz = 0.0f;          // horizontal velocity, bricks per second
    float vy = 0.0f;
    bool grounded = true;
    float eye_y = 14.4f;                 // smoothed eye height (steps do not jolt the view)
    float bob = 0.0f;                    // walking phase, for the head bob
};

struct PlayerControls {
    float forward = 0.0f; // -1 .. 1
    float strafe = 0.0f;  // -1 (left) .. 1 (right)
    bool run = false;
    bool jump = false;
};

inline constexpr float kEyeHeight = 13.4f;   // 1.68 m
inline constexpr float kBodyRadius = 1.9f;   // 24 cm

// What a person on foot runs into.
struct Collider {
    const World* world = nullptr;
    const House* house = nullptr;
    std::vector<Obstacle> obstacles;          // vehicles
    bool door_on = false;                     // the door leaf: a segment from a to b
    float door_ax = 0.0f, door_az = 0.0f, door_bx = 0.0f, door_bz = 0.0f;
};

// Is the point (world bricks) inside something solid for a person?
bool solid_for_player(const Collider& c, Vec3 p);

// Would a body standing with its feet at (x, y, z) overlap anything?
bool player_blocked(const Collider& c, float x, float y, float z);

// Highest floor under (x, z) between y_top and y_bottom (the top of the solid there), or
// y_bottom - 1 if there is none.
float floor_under(const Collider& c, float x, float z, float y_top, float y_bottom);

// Moves the player for one frame. Returns true if anything changed.
bool step_player(Player& p, const Collider& c, const PlayerControls& in, float dt);

// The eye, and the direction the player looks.
Vec3 player_eye(const Player& p);
Vec3 player_look(const Player& p);
