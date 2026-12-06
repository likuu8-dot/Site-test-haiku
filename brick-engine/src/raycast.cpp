#include "raycast.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "corn.h"
#include "detail.h"
#include "meadow.h"

namespace {

// Walks the 8x8x8 micro grid of one brick, from t_in to t_out along the ray.
// axis and sign describe the face the ray entered the brick through (axis -1: it started inside).
bool trace_block(const DetailBlock& b, const int cell[3], const Ray& ray, float t_in, float t_out,
                 int axis, float sign, Hit& hit, int& part) {
    const float kInf = std::numeric_limits<float>::infinity();
    const float size = 1.0f / float(kMicro);
    int m[3], step[3];
    float t_next[3], t_delta[3];
    for (int a = 0; a < 3; ++a) {
        const float o = ray.origin[a];
        const float d = ray.dir[a];
        const float local = (o + d * t_in - float(cell[a])) * float(kMicro);
        m[a] = std::clamp(int(std::floor(local)), 0, kMicro - 1);
        if (d > 0.0f) {
            step[a] = 1;
            t_next[a] = (float(cell[a]) + float(m[a] + 1) * size - o) / d;
            t_delta[a] = size / d;
        } else if (d < 0.0f) {
            step[a] = -1;
            t_next[a] = (float(cell[a]) + float(m[a]) * size - o) / d;
            t_delta[a] = -size / d;
        } else {
            step[a] = 0;
            t_next[a] = kInf;
            t_delta[a] = kInf;
        }
    }

    float t = t_in;
    for (;;) {
        const int bit = m[2] * kMicro + m[0];
        if ((b.occupied[m[1]] >> bit) & 1u) {
            part = int((b.part_lo[m[1]] >> bit) & 1u) | (int((b.part_hi[m[1]] >> bit) & 1u) << 1);
            hit.t = t;
            hit.micro = m[0] + kMicro * (m[1] + kMicro * m[2]);
            if (axis >= 0) hit.normal[axis] = sign;
            return true;
        }
        int a = 0;
        if (t_next[1] < t_next[a]) a = 1;
        if (t_next[2] < t_next[a]) a = 2;
        t = t_next[a];
        if (t > t_out) return false;
        m[a] += step[a];
        if (m[a] < 0 || m[a] >= kMicro) return false;
        t_next[a] += t_delta[a];
        axis = a;
        sign = -float(step[a]);
    }
}

Hit cast_grid(const World& world, const Ray& ray, float max_t) {
    Hit hit;
    const float kInf = std::numeric_limits<float>::infinity();
    const int dims[3] = {world.nx(), world.ny(), world.nz()};

    // 1. Clip the ray against the grid box (slab test) to get the interval [t0, t1].
    float t0 = 0.0f;
    float t1 = max_t;
    int entry_axis = -1;
    for (int a = 0; a < 3; ++a) {
        const float o = ray.origin[a];
        const float d = ray.dir[a];
        const float hi = float(dims[a]);
        if (d == 0.0f) {
            if (o < 0.0f || o > hi) return hit; // parallel and outside the slab
            continue;
        }
        float tn = (0.0f - o) / d;
        float tf = (hi - o) / d;
        if (tn > tf) std::swap(tn, tf);
        if (tn > t0) {
            t0 = tn;
            entry_axis = a;
        }
        t1 = std::min(t1, tf);
        if (t0 > t1) return hit;
    }

    // 2. Starting cell and DDA state for each axis.
    const Vec3 p = ray.origin + ray.dir * t0;
    int cell[3], step[3];
    float t_next[3], t_delta[3];
    for (int a = 0; a < 3; ++a) {
        const float o = ray.origin[a];
        const float d = ray.dir[a];
        cell[a] = std::clamp(int(std::floor(p[a])), 0, dims[a] - 1);
        if (d > 0.0f) {
            step[a] = 1;
            t_next[a] = (float(cell[a] + 1) - o) / d; // distance to the next +face
            t_delta[a] = 1.0f / d;
        } else if (d < 0.0f) {
            step[a] = -1;
            t_next[a] = (float(cell[a]) - o) / d;     // distance to the next -face
            t_delta[a] = -1.0f / d;
        } else {
            step[a] = 0;
            t_next[a] = kInf;
            t_delta[a] = kInf;
        }
    }

    // 3. Walk the cells until a brick is found or we leave the grid.
    int normal_axis = entry_axis;
    float normal_sign = 0.0f;
    if (entry_axis >= 0)
        normal_sign = ray.dir[entry_axis] > 0.0f ? -1.0f : 1.0f;

    float t = t0;
    while (t <= t1) {
        // Empty chunk of 8 x 8 x 8 bricks: jump to where the ray leaves it.
        const int sh = World::kChunkShift;
        if (world.chunk_empty(cell[0] >> sh, cell[1] >> sh, cell[2] >> sh)) {
            float te = kInf;
            int ea = -1;
            for (int a = 0; a < 3; ++a) {
                if (step[a] == 0) continue;
                const int face = step[a] > 0 ? ((cell[a] >> sh) + 1) << sh : (cell[a] >> sh) << sh;
                const float tb = (float(face) - ray.origin[a]) / ray.dir[a];
                if (tb < te) {
                    te = tb;
                    ea = a;
                }
            }
            if (ea < 0 || te > t1) break;
            int next[3];
            for (int a = 0; a < 3; ++a) {
                if (a == ea) {
                    next[a] = step[a] > 0 ? ((cell[a] >> sh) + 1) << sh : ((cell[a] >> sh) << sh) - 1;
                } else {
                    const int lo = (cell[a] >> sh) << sh;
                    next[a] = std::clamp(int(std::floor(ray.origin[a] + ray.dir[a] * te)), lo, std::min(lo + (1 << sh), dims[a]) - 1);
                }
            }
            if (next[ea] < 0 || next[ea] >= dims[ea]) break;
            for (int a = 0; a < 3; ++a) {
                cell[a] = next[a];
                if (step[a] > 0) t_next[a] = (float(cell[a] + 1) - ray.origin[a]) / ray.dir[a];
                else if (step[a] < 0) t_next[a] = (float(cell[a]) - ray.origin[a]) / ray.dir[a];
            }
            t = te;
            normal_axis = ea;
            normal_sign = -float(step[ea]);
            continue;
        }

        const uint8_t m = world.get(cell[0], cell[1], cell[2]);
        if (m == Corn && world.corn) {
            // A brick of the corn field: standing plants, or stubble where it was harvested.
            if (const DetailBlock* b = world.corn->block(cell[0], cell[1], cell[2])) {
                const float t_out = std::min({t_next[0], t_next[1], t_next[2], t1});
                int part = 0;
                if (trace_block(*b, cell, ray, t, t_out, normal_axis, normal_sign, hit, part)) {
                    hit.hit = true;
                    hit.x = cell[0];
                    hit.y = cell[1];
                    hit.z = cell[2];
                    hit.material = world.corn->part_material[part];
                    return hit;
                }
            }
        } else if (world.meadow && (m == TallGrass || m == FlowerPink || m == FlowerYellow || m == FlowerWhite || m == Stubble || m == Swath)) {
            // Grass blades and flowers.
            if (const DetailBlock* b = world.meadow->block(m, cell[0], cell[1], cell[2])) {
                const float t_out = std::min({t_next[0], t_next[1], t_next[2], t1});
                int part = 0;
                if (trace_block(*b, cell, ray, t, t_out, normal_axis, normal_sign, hit, part)) {
                    hit.hit = true;
                    hit.x = cell[0];
                    hit.y = cell[1];
                    hit.z = cell[2];
                    hit.material = world.meadow->part_material(m, part);
                    return hit;
                }
            }
        } else if (m == Wheat && world.detail) {
            // A brick of the wheat field: look for a plant in its micro-voxels.
            if (const DetailBlock* b = world.detail->block(cell[0], cell[1], cell[2])) {
                const float t_out = std::min({t_next[0], t_next[1], t_next[2], t1});
                int part = 0;
                if (trace_block(*b, cell, ray, t, t_out, normal_axis, normal_sign, hit, part)) {
                    hit.hit = true;
                    hit.x = cell[0];
                    hit.y = cell[1];
                    hit.z = cell[2];
                    hit.material = world.detail->part_material[part];
                    return hit;
                }
            }
        } else if (m != Empty && m != Blocker && !passes(ray.pass, m)) {
            hit.hit = true;
            hit.x = cell[0];
            hit.y = cell[1];
            hit.z = cell[2];
            hit.material = m;
            hit.t = t;
            if (normal_axis >= 0) hit.normal[normal_axis] = normal_sign;
            return hit;
        }

        // Step into the neighbour across the nearest face.
        int a = 0;
        if (t_next[1] < t_next[a]) a = 1;
        if (t_next[2] < t_next[a]) a = 2;
        t = t_next[a];
        if (t > t1) break;
        cell[a] += step[a];
        t_next[a] += t_delta[a];
        if (cell[a] < 0 || cell[a] >= dims[a]) break;
        normal_axis = a;
        normal_sign = -float(step[a]);
    }
    return hit;
}

} // namespace

Hit cast_ray(const World& world, const Ray& ray, float max_t) {
    Hit best = cast_grid(world, ray, max_t);
    bool crossed = false;
    for (const RayObject* obj : world.objects) {
        Hit h;
        const bool hit = obj->trace(ray, best.hit ? best.t : max_t, h);
        crossed = crossed || h.crossed_glass;
        if (hit) best = h;
    }
    best.crossed_glass = crossed;
    return best;
}
