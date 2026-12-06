#pragma once

#include <vector>

#include "character.h"
#include "micromodel.h"
#include "raycast.h"
#include "vec3.h"

// A mowing scythe of the Austrian type, at real size, from micro-voxels of 3.9 mm (model units
// of 3.125 cm, like the farmer):
//   - a wooden snath (ash) 1.50 m long, 26 x 30 mm, gently bowed, with two turned grips 12 cm
//     long: one near the top end for the left hand, one 66 cm further down for the right;
//     each grip is held by a steel clamp with a bolt;
//   - a blade 70 cm long, 6 cm wide at the heel and narrowing to a point, curved (a radius of
//     about 1.6 m), dark blued steel with a raised rib along the back and a bright honed edge
//     on the inner side; its tang is held at the end of the snath by a steel ring with two bolts.
//
// Model space is the farmer's own space in the mowing stance: x to the left, y up from the
// ground, z forward, origin between the feet. At rest the blade lies flat just above the
// ground, 1.2-1.4 m in front of him and to the right, pointing left.

struct ScytheGrips {
    Vec3 top, lower;  // middle of each grip, model units
    Vec3 dir;         // the direction the grips stick out
};

MicroModel make_scythe(ScytheGrips& grips);

// The stroke: wind up to the right, sweep the blade right to left over the ground, lift it and
// bring it back. t is the time since the stroke began.
inline constexpr float kSwingTime = 1.1f;
struct ScythePose {
    float turn = 0.0f;  // rotation about the farmer's vertical axis (> 0: towards the left)
    float lift = 0.0f;  // model units above the rest pose
    bool cutting = false;
};
ScythePose scythe_pose(float t);

// Where the blade is in the farmer's space for a pose: its heel and its tip (model units).
void blade_line(const ScythePose& pose, Vec3& heel, Vec3& tip);

// The scythe in the farmer's hands, seen in first person: the scythe and his two arms.
class HeldScythe : public RayObject {
public:
    HeldScythe(const MicroModel& scythe, const ScytheGrips& grips, const CharacterModel& body)
        : scythe_(scythe), grips_(grips), body_(body) {}
    // Places it for a farmer standing at feet (world), facing yaw, in a pose. visible = false
    // hides it (put away).
    void set(Vec3 feet, float yaw, const ScythePose& pose, bool visible);
    bool trace(const Ray& ray, float max_t, Hit& hit) const override;

    // World position of a point of the farmer's space (model units) in the current placement.
    Vec3 to_world(Vec3 local) const;

private:
    struct Placed {
        const MicroModel* model;
        Vec3 o, ax, ay, az; // part space to world: world = o + (ax * x + ay * y + az * z) * scale
    };
    const MicroModel& scythe_;
    ScytheGrips grips_;
    const CharacterModel& body_;
    std::vector<Placed> parts_;
    Vec3 feet_;
    float yaw_ = 0.0f;
    Vec3 centre_;
    float radius_ = 0.0f;
};
