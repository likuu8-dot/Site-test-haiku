#pragma once

#include <cmath>

#include "micromodel.h"
#include "raycast.h"
#include "vec3.h"

// Placement of something on the ground: a point and a heading. Forward = (sin yaw, 0, cos yaw),
// side = (cos yaw, 0, -sin yaw), which is the left of something driving forward. Local space:
// x to the side, y up, z forward; at yaw 0 it is the same as world space.
struct Frame {
    Vec3 side, fwd;
    explicit Frame(float yaw)
        : side{std::cos(yaw), 0.0f, -std::sin(yaw)}, fwd{std::sin(yaw), 0.0f, std::cos(yaw)} {}
    Vec3 to_local(Vec3 v) const { return {dot(v, side), v.y, dot(v, fwd)}; }
    Vec3 to_world(Vec3 v) const { return side * v.x + Vec3{0.0f, v.y, 0.0f} + fwd * v.z; }
};

// A MicroModel standing in the world: moved, turned about the vertical axis, and scaled
// (scale = world bricks per model brick, so 0.5 gives micro-voxels half the usual size).
class ModelObject : public RayObject {
public:
    ModelObject(const MicroModel& model, Vec3 position, float yaw = 0.0f, float scale = 1.0f)
        : model_(model), position_(position), frame_(yaw), scale_(scale) {
        const Vec3 lo = model.lo(), hi = model.hi();
        centre_ = (lo + hi) * 0.5f;
        radius_ = length(hi - lo) * 0.5f * scale;
        centre_world_ = position + frame_.to_world(centre_ * scale);
    }

    // Moves and turns it (a door on its hinges).
    void set_pose(Vec3 position, float yaw) {
        position_ = position;
        frame_ = Frame(yaw);
        centre_world_ = position + frame_.to_world(centre_ * scale_);
    }

    bool trace(const Ray& ray, float max_t, Hit& hit) const override {
        const Vec3 oc = ray.origin - centre_world_;
        const float b = dot(oc, ray.dir), c = dot(oc, oc) - radius_ * radius_;
        const float disc = b * b - c;
        if (disc < 0.0f) return false;
        const float sq = std::sqrt(disc);
        if (-b + sq < 0.0f || -b - sq > max_t) return false;

        const float inv = 1.0f / scale_;
        const Vec3 o = frame_.to_local(ray.origin - position_) * inv;
        const Vec3 d = frame_.to_local(ray.dir);
        MicroModel::TraceHit th;
        const bool found = model_.trace(o, d, max_t * inv, th, ray.pass);
        hit.crossed_glass = th.crossed_glass;
        if (!found) return false;
        hit.hit = true;
        hit.t = th.t * scale_;
        hit.material = th.material;
        hit.normal = frame_.to_world(th.normal);
        hit.x = th.mx;
        hit.y = th.my;
        hit.z = th.mz;
        return true;
    }

private:
    const MicroModel& model_;
    Vec3 position_;
    Frame frame_;
    float scale_;
    Vec3 centre_, centre_world_;
    float radius_;
};
