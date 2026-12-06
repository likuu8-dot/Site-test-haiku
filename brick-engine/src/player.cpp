#include "player.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kGravity = 78.5f;     // 9.81 m/s2 in bricks
constexpr float kStepUp = 2.8f;       // 35 cm: a stair or a kerb, not a chair
constexpr float kBodyTop = 13.8f;     // 1.72 m: the head ducks a little under beams
constexpr float kWalk = 11.2f;        // 1.4 m/s
constexpr float kRun = 26.0f;         // 3.25 m/s
constexpr float kJump = 22.0f;        // about 40 cm high

float sq(float v) { return v * v; }

bool walkable(uint8_t m) {
    return m == Empty || m == FlowerPink || m == FlowerYellow || m == FlowerWhite || m == TallGrass ||
           m == Stubble || m == Swath || m == Corn || m == Wheat;
}

// Distance from a point to a segment, in the ground plane.
float segment_distance(float px, float pz, float ax, float az, float bx, float bz) {
    const float dx = bx - ax, dz = bz - az;
    const float len2 = dx * dx + dz * dz;
    const float t = len2 > 0.0f ? std::clamp(((px - ax) * dx + (pz - az) * dz) / len2, 0.0f, 1.0f) : 0.0f;
    return std::hypot(px - (ax + dx * t), pz - (az + dz * t));
}

} // namespace

bool solid_for_player(const Collider& c, Vec3 p) {
    if (c.house) {
        const Vec3 q = p - c.house->origin;
        const Vec3 lo = c.house->model.lo(), hi = c.house->model.hi();
        if (q.x >= lo.x && q.y >= lo.y && q.z >= lo.z && q.x < hi.x && q.y < hi.y && q.z < hi.z &&
            c.house->model.material_at(q) != Empty)
            return true;
    }
    const int x = int(std::floor(p.x)), y = int(std::floor(p.y)), z = int(std::floor(p.z));
    const uint8_t m = c.world->get(x, y, z);
    if (m == Blocker && c.house && inside_house(*c.house, p.x, p.z)) return false; // the house is its own model
    return !walkable(m);
}

bool player_blocked(const Collider& c, float x, float y, float z) {
    const World& w = *c.world;
    if (x < 4.0f || z < 4.0f || x > float(w.nx()) - 4.0f || z > float(w.nz()) - 4.0f) return true;
    if (w.get(int(std::floor(x)), 0, int(std::floor(z))) == Water) return true; // not into the pond
    for (const Obstacle& o : c.obstacles)
        if (sq(x - o.x) + sq(z - o.z) < sq(o.r + kBodyRadius)) return true;
    if (c.door_on && y < c.house->origin.y + 18.4f &&
        segment_distance(x, z, c.door_ax, c.door_az, c.door_bx, c.door_bz) < kBodyRadius + 0.35f)
        return true;

    static const float ring[13][2] = {{0.0f, 0.0f},       {1.0f, 0.0f},        {0.707f, 0.707f},  {0.0f, 1.0f},
                                      {-0.707f, 0.707f},  {-1.0f, 0.0f},       {-0.707f, -0.707f}, {0.0f, -1.0f},
                                      {0.707f, -0.707f},  {0.5f, 0.0f},        {0.0f, 0.5f},      {-0.5f, 0.0f},
                                      {0.0f, -0.5f}};
    for (float h = kStepUp + 0.1f; h <= kBodyTop; h += 0.55f)
        for (const auto& r : ring)
            if (solid_for_player(c, Vec3{x + r[0] * kBodyRadius, y + h, z + r[1] * kBodyRadius})) return true;
    return false;
}

float floor_under(const Collider& c, float x, float z, float y_top, float y_bottom) {
    static const float feet[5][2] = {{0.0f, 0.0f}, {1.1f, 0.0f}, {-1.1f, 0.0f}, {0.0f, 1.1f}, {0.0f, -1.1f}};
    float best = y_bottom - 1.0f;
    const float step = 1.0f / 8.0f;
    for (const auto& f : feet) {
        // Walk down the column of micro-voxel layers (the grid and the house share them).
        for (float py = std::floor(y_top * 8.0f) / 8.0f + step * 0.5f; py > std::max(best, y_bottom); py -= step) {
            if (solid_for_player(c, Vec3{x + f[0], py, z + f[1]})) {
                best = std::max(best, std::floor(py * 8.0f) / 8.0f + step);
                break;
            }
        }
    }
    return best;
}

bool step_player(Player& p, const Collider& c, const PlayerControls& in, float dt) {
    const float x0 = p.x, y0 = p.y, z0 = p.z, e0 = p.eye_y;

    // Where the legs want to go: forward and sideways, relative to the view.
    const float sy = std::sin(p.yaw), cy = std::cos(p.yaw);
    float wx = sy * in.forward - cy * in.strafe;
    float wz = cy * in.forward + sy * in.strafe;
    const float wl = std::hypot(wx, wz);
    const float speed = in.run && in.forward > 0.0f ? kRun : (in.forward < 0.0f ? kWalk * 0.6f : kWalk);
    if (wl > 1.0f) {
        wx /= wl;
        wz /= wl;
    }
    const float accel = (p.grounded ? 70.0f : 12.0f) * dt;
    const auto approach = [&](float v, float target) { return v + std::clamp(target - v, -accel, accel); };
    p.vx = approach(p.vx, wx * speed);
    p.vz = approach(p.vz, wz * speed);

    // Horizontal move: up a step if there is one, sliding along walls.
    const auto try_move = [&](float nx, float nz) {
        float ny = p.y;
        if (p.grounded) {
            const float f = floor_under(c, nx, nz, p.y + kStepUp, p.y - 0.01f);
            if (f > p.y) ny = f;
        }
        if (player_blocked(c, nx, ny, nz)) return false;
        p.x = nx;
        p.z = nz;
        p.y = ny;
        return true;
    };
    const float dx = p.vx * dt, dz = p.vz * dt;
    if (dx != 0.0f || dz != 0.0f) {
        if (!try_move(p.x + dx, p.z + dz)) {
            const bool mx = std::fabs(dx) > 1e-4f && try_move(p.x + dx, p.z);
            if (!mx) p.vx = 0.0f;
            const bool mz = std::fabs(dz) > 1e-4f && try_move(p.x, p.z + dz);
            if (!mz) p.vz = 0.0f;
        }
    }

    // Vertical: stand on the floor, walk down stairs, or fall.
    if (p.grounded && in.jump) {
        p.vy = kJump;
        p.grounded = false;
    }
    if (p.grounded) {
        const float f = floor_under(c, p.x, p.z, p.y + 0.5f, p.y - kStepUp - 0.1f);
        if (f >= p.y - kStepUp - 0.05f) {
            p.y = f;
        } else {
            p.grounded = false;
            p.vy = 0.0f;
        }
    }
    if (!p.grounded) {
        p.vy -= kGravity * dt;
        const float ny = p.y + p.vy * dt;
        if (p.vy > 0.0f && player_blocked(c, p.x, ny, p.z)) {
            p.vy = 0.0f; // bumped the head
        } else {
            const float f = floor_under(c, p.x, p.z, p.y + 0.5f, std::min(ny, p.y) - 1.0f);
            if (ny <= f) {
                p.y = f;
                p.vy = 0.0f;
                p.grounded = true;
            } else {
                p.y = ny;
            }
        }
    }

    // The eyes follow the feet smoothly up and down steps, and bob a little when walking.
    const float target = p.y + kEyeHeight;
    if (!p.grounded || std::fabs(target - p.eye_y) > 6.0f)
        p.eye_y = target;
    else
        p.eye_y += (target - p.eye_y) * std::min(1.0f, dt * 12.0f);
    const float v = std::hypot(p.vx, p.vz);
    if (p.grounded) p.bob = std::remainder(p.bob + v * dt * 0.62f, 2.0f * 3.14159265f);

    return p.x != x0 || p.y != y0 || p.z != z0 || p.eye_y != e0 || v > 0.0f;
}

Vec3 player_eye(const Player& p) {
    const float v = std::min(1.0f, std::hypot(p.vx, p.vz) / kRun);
    return {p.x, p.eye_y + 0.16f * v * std::sin(2.0f * p.bob), p.z};
}

Vec3 player_look(const Player& p) {
    return {std::cos(p.pitch) * std::sin(p.yaw), std::sin(p.pitch), std::cos(p.pitch) * std::cos(p.yaw)};
}
