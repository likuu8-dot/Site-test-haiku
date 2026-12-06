#include "micromodel.h"

#include "raycast.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <thread>
#include <utility>

MicroModel::MicroModel(Vec3 lo, Vec3 hi) : lo_(lo), hi_(hi) {
    nx_ = int(std::ceil(hi.x - lo.x));
    ny_ = int(std::ceil(hi.y - lo.y));
    nz_ = int(std::ceil(hi.z - lo.z));
}

void MicroModel::paint(Vec3 box_lo, Vec3 box_hi, std::function<uint8_t(Vec3)> material_at) {
    shapes_.push_back(Shape{box_lo, box_hi, std::move(material_at)});
}

void MicroModel::bake() {
    index_.assign(size_t(nx_) * size_t(ny_) * size_t(nz_), -1);
    blocks_.clear();
    const float step = 1.0f / float(kRes);

    // Shapes sorted into cells of 8 x 8 x 8 bricks, so each brick only looks at the shapes near it.
    constexpr int kCell = 8;
    const int cx = (nx_ + kCell - 1) / kCell, cy = (ny_ + kCell - 1) / kCell, cz = (nz_ + kCell - 1) / kCell;
    std::vector<std::vector<int>> cells(size_t(cx) * size_t(cy) * size_t(cz));
    const auto cell_of = [&](float v, float lo, int n) {
        return std::clamp(int(std::floor((v - lo) / float(kCell))), 0, n - 1);
    };
    for (size_t i = 0; i < shapes_.size(); ++i) {
        const Shape& s = shapes_[i];
        if (s.hi.x < lo_.x || s.hi.y < lo_.y || s.hi.z < lo_.z || s.lo.x > hi_.x || s.lo.y > hi_.y || s.lo.z > hi_.z)
            continue;
        for (int y = cell_of(s.lo.y, lo_.y, cy); y <= cell_of(s.hi.y, lo_.y, cy); ++y)
            for (int z = cell_of(s.lo.z, lo_.z, cz); z <= cell_of(s.hi.z, lo_.z, cz); ++z)
                for (int x = cell_of(s.lo.x, lo_.x, cx); x <= cell_of(s.hi.x, lo_.x, cx); ++x)
                    cells[(size_t(y) * size_t(cz) + size_t(z)) * size_t(cx) + size_t(x)].push_back(int(i));
    }

    // Each layer of bricks is baked by one thread into its own list, then the lists are joined.
    std::vector<std::vector<std::pair<int, Block>>> layers(static_cast<size_t>(ny_));
    const unsigned threads = std::max(1u, std::thread::hardware_concurrency());
    std::vector<std::thread> pool;
    for (unsigned j = 0; j < threads; ++j)
        pool.emplace_back([&, j] {
            std::vector<const Shape*> near;
            for (int by = int(j); by < ny_; by += int(threads))
                for (int bz = 0; bz < nz_; ++bz)
                    for (int bx = 0; bx < nx_; ++bx) {
                        const Vec3 b0 = lo_ + Vec3{float(bx), float(by), float(bz)};
                        const Vec3 b1 = b0 + Vec3{1.0f, 1.0f, 1.0f};
                        near.clear();
                        const auto& cand = cells[(size_t(by / kCell) * size_t(cz) + size_t(bz / kCell)) * size_t(cx) +
                                                 size_t(bx / kCell)];
                        for (const int i : cand) {
                            const Shape& s = shapes_[size_t(i)];
                            if (s.lo.x <= b1.x && s.hi.x >= b0.x && s.lo.y <= b1.y && s.hi.y >= b0.y &&
                                s.lo.z <= b1.z && s.hi.z >= b0.z)
                                near.push_back(&s);
                        }
                        if (near.empty()) continue;

                        Block block(size_t(kRes * kRes * kRes), 0);
                        bool any = false;
                        for (int y = 0; y < kRes; ++y)
                            for (int z = 0; z < kRes; ++z)
                                for (int x = 0; x < kRes; ++x) {
                                    const Vec3 p = b0 + Vec3{(float(x) + 0.5f) * step, (float(y) + 0.5f) * step,
                                                             (float(z) + 0.5f) * step};
                                    uint8_t m = 0;
                                    for (const Shape* s : near) {
                                        // A shape only paints inside its own box.
                                        if (p.x < s->lo.x || p.x > s->hi.x || p.y < s->lo.y || p.y > s->hi.y ||
                                            p.z < s->lo.z || p.z > s->hi.z)
                                            continue;
                                        const uint8_t v = s->material_at(p);
                                        if (v != kSkip) m = v;
                                    }
                                    block[size_t((y * kRes + z) * kRes + x)] = m;
                                    any = any || m != 0;
                                }
                        if (any) layers[size_t(by)].emplace_back(brick_index(bx, by, bz), std::move(block));
                    }
        });
    for (auto& t : pool) t.join();

    for (auto& layer : layers)
        for (auto& [i, block] : layer) {
            index_[size_t(i)] = int(blocks_.size());
            blocks_.push_back(std::move(block));
        }
    shapes_.clear();
    shapes_.shrink_to_fit();
}

bool MicroModel::trace(Vec3 origin, Vec3 dir, float max_t, TraceHit& hit, uint8_t pass) const {
    hit.crossed_glass = false;
    const float kInf = std::numeric_limits<float>::infinity();
    const int dims[3] = {nx_, ny_, nz_};
    const Vec3 o = origin - lo_; // in bricks from the model corner

    // Clip the ray to the model box.
    float t0 = 0.0f, t1 = max_t;
    int axis = -1;
    for (int a = 0; a < 3; ++a) {
        if (dir[a] == 0.0f) {
            if (o[a] < 0.0f || o[a] > float(dims[a])) return false;
            continue;
        }
        float tn = (0.0f - o[a]) / dir[a], tf = (float(dims[a]) - o[a]) / dir[a];
        if (tn > tf) std::swap(tn, tf);
        if (tn > t0) {
            t0 = tn;
            axis = a;
        }
        t1 = std::min(t1, tf);
        if (t0 > t1) return false;
    }

    // Two levels: walk the bricks (DDA), and only inside bricks that hold something,
    // walk their micro-voxels.
    const Vec3 start = o + dir * t0;
    int c[3], step[3];
    float t_next[3], t_delta[3];
    for (int a = 0; a < 3; ++a) {
        c[a] = std::clamp(int(std::floor(start[a])), 0, dims[a] - 1);
        if (dir[a] > 0.0f) {
            step[a] = 1;
            t_next[a] = (float(c[a] + 1) - o[a]) / dir[a];
            t_delta[a] = 1.0f / dir[a];
        } else if (dir[a] < 0.0f) {
            step[a] = -1;
            t_next[a] = (float(c[a]) - o[a]) / dir[a];
            t_delta[a] = -1.0f / dir[a];
        } else {
            step[a] = 0;
            t_next[a] = kInf;
            t_delta[a] = kInf;
        }
    }

    float t = t0;
    for (;;) {
        const int bi = index_[size_t(brick_index(c[0], c[1], c[2]))];
        if (bi >= 0) {
            const float t_out = std::min({t_next[0], t_next[1], t_next[2], t1});
            if (trace_brick(blocks_[size_t(bi)], c, o, dir, t, t_out, axis, pass, hit)) return true;
        }
        int a = 0;
        if (t_next[1] < t_next[a]) a = 1;
        if (t_next[2] < t_next[a]) a = 2;
        t = t_next[a];
        if (t > t1) return false;
        c[a] += step[a];
        if (c[a] < 0 || c[a] >= dims[a]) return false;
        t_next[a] += t_delta[a];
        axis = a;
    }
}

// Micro-voxel DDA inside one brick, from t_in to t_out. o is the ray origin in bricks from the
// model corner. axis is the face the ray entered through (-1: it started inside).
bool MicroModel::trace_brick(const Block& b, const int c[3], Vec3 o, Vec3 dir, float t_in, float t_out,
                             int axis, uint8_t pass, TraceHit& hit) const {
    const float kInf = std::numeric_limits<float>::infinity();
    const float size = 1.0f / float(kRes);
    int m[3], step[3];
    float t_next[3], t_delta[3];
    for (int a = 0; a < 3; ++a) {
        const float local = (o[a] + dir[a] * t_in - float(c[a])) * float(kRes);
        m[a] = std::clamp(int(std::floor(local)), 0, kRes - 1);
        if (dir[a] > 0.0f) {
            step[a] = 1;
            t_next[a] = (float(c[a]) + float(m[a] + 1) * size - o[a]) / dir[a];
            t_delta[a] = size / dir[a];
        } else if (dir[a] < 0.0f) {
            step[a] = -1;
            t_next[a] = (float(c[a]) + float(m[a]) * size - o[a]) / dir[a];
            t_delta[a] = -size / dir[a];
        } else {
            step[a] = 0;
            t_next[a] = kInf;
            t_delta[a] = kInf;
        }
    }
    float t = t_in;
    for (;;) {
        const uint8_t v = b[size_t((m[1] * kRes + m[2]) * kRes + m[0])];
        if (v != 0 && passes(pass, v)) {
            hit.crossed_glass = hit.crossed_glass || v == ClearGlass;
        } else if (v != 0) {
            hit.t = t;
            hit.material = v;
            hit.normal = Vec3{};
            if (axis >= 0) hit.normal[axis] = dir[axis] > 0.0f ? -1.0f : 1.0f;
            hit.mx = c[0] * kRes + m[0];
            hit.my = c[1] * kRes + m[1];
            hit.mz = c[2] * kRes + m[2];
            return true;
        }
        int a = 0;
        if (t_next[1] < t_next[a]) a = 1;
        if (t_next[2] < t_next[a]) a = 2;
        t = t_next[a];
        if (t > t_out) return false;
        m[a] += step[a];
        if (m[a] < 0 || m[a] >= kRes) return false;
        t_next[a] += t_delta[a];
        axis = a;
    }
}

std::vector<Vec3> MicroModel::occupied_brick_centres() const {
    std::vector<Vec3> out;
    for (int y = 0; y < ny_; ++y)
        for (int z = 0; z < nz_; ++z)
            for (int x = 0; x < nx_; ++x)
                if (index_[size_t(brick_index(x, y, z))] >= 0)
                    out.push_back(lo_ + Vec3{float(x) + 0.5f, float(y) + 0.5f, float(z) + 0.5f});
    return out;
}

uint8_t MicroModel::material_at(Vec3 p) const {
    const Vec3 o = p - lo_;
    const int mx = int(std::floor(o.x * float(kRes))), my = int(std::floor(o.y * float(kRes))),
              mz = int(std::floor(o.z * float(kRes)));
    if (mx < 0 || my < 0 || mz < 0 || mx >= nx_ * kRes || my >= ny_ * kRes || mz >= nz_ * kRes || index_.empty())
        return 0;
    const int bi = index_[size_t(brick_index(mx / kRes, my / kRes, mz / kRes))];
    if (bi < 0) return 0;
    return blocks_[size_t(bi)][size_t(((my % kRes) * kRes + (mz % kRes)) * kRes + (mx % kRes))];
}
