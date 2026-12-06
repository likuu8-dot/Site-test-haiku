#pragma once

#include <string>
#include <vector>

#include "micromodel.h"
#include "raycast.h"
#include "renderer.h"
#include "vec3.h"
#include "world.h"

class CornField;

// A large modern combine harvester (about 470 hp, a 14.1 m3 grain tank) with an 8-row corn
// header for rows 76 cm apart (6.1 m wide), at real size, built from 7.8 mm micro-voxels:
//   drive tyres 2.05 m tall, steering rear tyres 1.63 m, wheelbase 3.9 m, 9 m long without the
//   header, cab roof at 4.1 m. Green body, yellow rims, a glass cab with a driver, a grain tank
//   with raised extensions, an unloading auger that swings out to the left, a straw chopper.
//
// Combine-local space: x to the left, y up from the ground, z forward; the origin is the middle
// of the front (drive) axle on the ground. The rear wheels steer.

struct CombinePose {
    float x = 0.0f, z = 0.0f; // world position of the origin
    float yaw = 0.0f;         // forward = (sin yaw, 0, cos yaw)
};

struct Combine {
    CombinePose pose;
    float speed = 0.0f;       // bricks per second (8 = 1 m/s), negative = reverse
    float roll = 0.0f;        // distance rolled, in model units: turns the wheels
    float steer = 0.0f;       // rear wheel angle, radians
    bool running = false;     // header and threshing on (E)
    float spin = 0.0f;        // angle of the header auger
    float auger = 0.0f;       // unloading auger: 0 folded along the body, 1 swung out to the left
    bool auger_out = false;   // where the auger is going (U)
    bool unloading = false;   // grain flowing out of the auger
    float grain_m3 = 0.0f;    // in the tank
    float stored_m3 = 0.0f;   // delivered into the bins
    float harvested_m2 = 0.0f;
    std::string message;      // short status for the window title
};

struct CombineControls {
    float throttle = 0.0f;  // -1 .. 1
    float steer = 0.0f;     // -1 (left) .. 1 (right)
    bool brake = false;
    bool toggle_run = false;    // E: start / stop the header and threshing
    bool toggle_unload = false; // U: swing the auger out and unload / fold it back
};

inline constexpr float kTankM3 = 14.1f;

struct CombineModel {
    MicroModel body;          // with the header, the cab and the driver
    MicroModel front_wheel;   // axle along x, outer side +x
    MicroModel rear_wheel;
    MicroModel header_auger;  // cross auger of the header, axle along x
    MicroModel unload_auger;  // the tube from its pivot, pointing +z when folded
    MicroModel stream;        // grain falling from the spout
    std::vector<Vec3> collision_points; // combine-local, world units
};

CombineModel make_combine_model();

// The combine as an object traced in its own space. Call set() whenever it changes.
class CombineObject : public RayObject {
public:
    explicit CombineObject(const CombineModel& model) : model_(model) {}
    void set(const Combine& c) { c_ = c; }
    bool trace(const Ray& ray, float max_t, Hit& hit) const override;

private:
    const CombineModel& model_;
    Combine c_;
};

// Advances the combine by dt seconds: driving, harvesting the corn in front of the header,
// unloading into the pit of the grain elevator. Returns true if anything visible changed.
bool step_combine(Combine& c, const World& world, CornField& corn, const CombineModel& model,
                  const CombineControls& controls, float dt);

// World position of the end of the unloading auger's spout (where the grain falls from).
Vec3 auger_spout(const Combine& c);

// Work lights on the cab roof, pointing ahead and down.
std::vector<SpotLight> combine_lights(const Combine& c);
