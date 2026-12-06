#pragma once

#include <vector>

#include "micromodel.h"
#include "raycast.h"
#include "renderer.h"
#include "vec3.h"
#include "world.h"

// Position on the ground (world units) and heading. Forward = (sin yaw, 0, cos yaw).
// Tractor-local space: x to the side, y up from the ground, z forward; the pivot is in the
// middle of the wheelbase.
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

// A large modern farm tractor in the style of a Fendt 700 Vario, at about 1:3.5 of the real
// size, built from 3.1 mm micro-voxels. Body and wheels are separate models: the wheels spin.
struct TractorModel {
    MicroModel body;                     // in tractor-local space
    MicroModel rear_wheel;               // centred on the hub, axle along x, outer side +x
    MicroModel front_wheel;
    std::vector<Vec3> collision_points;  // tractor-local, about one per occupied brick
};

TractorModel make_tractor_model();

// The tractor as an object traced in its own space. Add it to world.objects to draw it,
// and call set() whenever the tractor moves.
class TractorObject : public RayObject {
public:
    explicit TractorObject(const TractorModel& model) : model_(model) {}
    void set(const Tractor& t) {
        pose_ = t.pose;
        roll_ = t.roll;
    }
    bool trace(const Ray& ray, float max_t, Hit& hit) const override;

private:
    const TractorModel& model_;
    Pose pose_;
    float roll_ = 0.0f;
};

// True if the tractor would overlap a solid world cell.
bool tractor_collides(const World& world, const TractorModel& model, const Pose& pose);

// Advances the tractor by dt seconds. Returns true if its pose or wheels changed.
bool step_tractor(Tractor& tractor, const World& world, const TractorModel& model,
                  const TractorControls& controls, float dt);

// Two headlights at the front of the bonnet, pointing forward and slightly down.
std::vector<SpotLight> headlights(const Pose& pose);
