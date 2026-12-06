#include "raycast.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

Hit cast_ray(const World& world, const Ray& ray, float max_t) {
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
        const uint8_t m = world.get(cell[0], cell[1], cell[2]);
        if (m != Empty) {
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
