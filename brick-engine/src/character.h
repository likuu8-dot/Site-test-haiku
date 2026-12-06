#pragma once

#include <vector>

#include "micromodel.h"
#include "raycast.h"
#include "vec3.h"
#include "world.h"

// A farmer at real size, built from micro-voxels of 3.9 mm (model units of 3.125 cm, 8 micro-
// voxels each). Proportions of an adult man 1.80 m tall: hip joints at 0.92 m, knees at 0.50 m,
// shoulders at 1.47 m (0.40 m apart), chin at 1.56 m, upper arm 33 cm, forearm 27 cm, hand
// 19 cm, foot 27 cm.
// He wears a cap, a plaid flannel shirt with the sleeves rolled up, jeans with a leather belt,
// laced work boots and a watch; he has a short beard. The body is jointed (hips, knees, ankles,
// shoulders, elbows) and walks or runs with a proper gait.
//
// Character-local space: x to the left, y up from the ground, z forward.

struct Walker {
    float x = 0.0f, z = 0.0f; // world position, between the feet
    float y = 1.0f;           // height of the soles (1 = on the ground)
    float yaw = 0.0f;         // forward = (sin yaw, 0, cos yaw)
    float speed = 0.0f;       // bricks per second along forward (8 = 1 m/s)
    float phase = 0.0f;       // walk cycle, radians
    bool visible = true;
};

struct WalkControls {
    float forward = 0.0f; // -1 .. 1
    float turn = 0.0f;    // -1 (left) .. 1 (right)
    bool run = false;
};

// Round obstacles that are not in the grid (the vehicles), in world bricks.
struct Obstacle {
    float x, z, r;
};

struct CharacterModel {
    MicroModel torso;          // hips, belt, shirt and neck; origin between the hip joints
    MicroModel head;           // origin on top of the neck
    MicroModel upper_arm;      // origin in the shoulder joint, hangs along -y
    MicroModel forearm_watch;  // left forearm and hand, with the watch; origin in the elbow
    MicroModel forearm;        // right forearm and hand (built as a left one, then mirrored)
    MicroModel thigh;          // origin in the hip joint
    MicroModel shin;           // origin in the knee, with the boot shaft
    MicroModel boot;           // origin in the ankle
};

CharacterModel make_character_model();

class CharacterObject : public RayObject {
public:
    explicit CharacterObject(const CharacterModel& model) : model_(model) {}
    void set(const Walker& w); // poses the body for the walker's speed and phase
    bool trace(const Ray& ray, float max_t, Hit& hit) const override;

private:
    struct Placed {
        const MicroModel* model;
        Vec3 o, ax, ay, az; // part space to character space (model units)
    };
    const CharacterModel& model_;
    Walker w_;
    std::vector<Placed> parts_;
};

// True if a person standing at (x, z) would be inside something solid.
bool walker_blocked(const World& world, const std::vector<Obstacle>& obstacles, float x, float z);

// Walks: W/S forward and back, A/D turn, run while held. Returns true if anything moved.
bool step_walker(Walker& w, const World& world, const std::vector<Obstacle>& obstacles, const WalkControls& c,
                 float dt);
