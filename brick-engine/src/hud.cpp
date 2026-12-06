#include "hud.h"

#include <algorithm>
#include <cmath>

namespace {

// 5 x 7 dots per character, one string per row ('#' = dot).
struct Glyph {
    char c;
    const char* rows[7];
};

const Glyph kFont[] = {
    {'A', {" ### ", "#   #", "#   #", "#####", "#   #", "#   #", "#   #"}},
    {'B', {"#### ", "#   #", "#   #", "#### ", "#   #", "#   #", "#### "}},
    {'C', {" ####", "#    ", "#    ", "#    ", "#    ", "#    ", " ####"}},
    {'D', {"#### ", "#   #", "#   #", "#   #", "#   #", "#   #", "#### "}},
    {'E', {"#####", "#    ", "#    ", "#### ", "#    ", "#    ", "#####"}},
    {'F', {"#####", "#    ", "#    ", "#### ", "#    ", "#    ", "#    "}},
    {'G', {" ####", "#    ", "#    ", "#  ##", "#   #", "#   #", " ### "}},
    {'H', {"#   #", "#   #", "#   #", "#####", "#   #", "#   #", "#   #"}},
    {'I', {" ### ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### "}},
    {'J', {"  ###", "   # ", "   # ", "   # ", "   # ", "#  # ", " ##  "}},
    {'K', {"#   #", "#  # ", "# #  ", "##   ", "# #  ", "#  # ", "#   #"}},
    {'L', {"#    ", "#    ", "#    ", "#    ", "#    ", "#    ", "#####"}},
    {'M', {"#   #", "## ##", "# # #", "# # #", "#   #", "#   #", "#   #"}},
    {'N', {"#   #", "##  #", "# # #", "#  ##", "#   #", "#   #", "#   #"}},
    {'O', {" ### ", "#   #", "#   #", "#   #", "#   #", "#   #", " ### "}},
    {'P', {"#### ", "#   #", "#   #", "#### ", "#    ", "#    ", "#    "}},
    {'Q', {" ### ", "#   #", "#   #", "#   #", "# # #", "#  # ", " ## #"}},
    {'R', {"#### ", "#   #", "#   #", "#### ", "# #  ", "#  # ", "#   #"}},
    {'S', {" ####", "#    ", "#    ", " ### ", "    #", "    #", "#### "}},
    {'T', {"#####", "  #  ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  "}},
    {'U', {"#   #", "#   #", "#   #", "#   #", "#   #", "#   #", " ### "}},
    {'V', {"#   #", "#   #", "#   #", "#   #", "#   #", " # # ", "  #  "}},
    {'W', {"#   #", "#   #", "#   #", "# # #", "# # #", "## ##", "#   #"}},
    {'X', {"#   #", "#   #", " # # ", "  #  ", " # # ", "#   #", "#   #"}},
    {'Y', {"#   #", "#   #", " # # ", "  #  ", "  #  ", "  #  ", "  #  "}},
    {'Z', {"#####", "    #", "   # ", "  #  ", " #   ", "#    ", "#####"}},
    {'0', {" ### ", "#   #", "#  ##", "# # #", "##  #", "#   #", " ### "}},
    {'1', {"  #  ", " ##  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### "}},
    {'2', {" ### ", "#   #", "    #", "   # ", "  #  ", " #   ", "#####"}},
    {'3', {"#### ", "    #", "    #", " ### ", "    #", "    #", "#### "}},
    {'4', {"   # ", "  ## ", " # # ", "#  # ", "#####", "   # ", "   # "}},
    {'5', {"#####", "#    ", "#### ", "    #", "    #", "#   #", " ### "}},
    {'6', {" ### ", "#    ", "#    ", "#### ", "#   #", "#   #", " ### "}},
    {'7', {"#####", "    #", "   # ", "  #  ", " #   ", " #   ", " #   "}},
    {'8', {" ### ", "#   #", "#   #", " ### ", "#   #", "#   #", " ### "}},
    {'9', {" ### ", "#   #", "#   #", " ####", "    #", "    #", " ### "}},
    {':', {"     ", "  #  ", "  #  ", "     ", "  #  ", "  #  ", "     "}},
    {'.', {"     ", "     ", "     ", "     ", "     ", " ##  ", " ##  "}},
    {',', {"     ", "     ", "     ", "     ", " ##  ", "  #  ", " #   "}},
    {'-', {"     ", "     ", "     ", "#####", "     ", "     ", "     "}},
    {'+', {"     ", "  #  ", "  #  ", "#####", "  #  ", "  #  ", "     "}},
    {'/', {"    #", "    #", "   # ", "  #  ", " #   ", "#    ", "#    "}},
    {'!', {"  #  ", "  #  ", "  #  ", "  #  ", "  #  ", "     ", "  #  "}},
    {'?', {" ### ", "#   #", "    #", "   # ", "  #  ", "     ", "  #  "}},
    {'(', {"   # ", "  #  ", " #   ", " #   ", " #   ", "  #  ", "   # "}},
    {')', {" #   ", "  #  ", "   # ", "   # ", "   # ", "  #  ", " #   "}},
    {'%', {"##  #", "##  #", "   # ", "  #  ", " #   ", "#  ##", "#  ##"}},
    {'|', {"  #  ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  "}},
};

const Glyph* glyph(char c) {
    if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    for (const Glyph& g : kFont)
        if (g.c == c) return &g;
    return nullptr;
}

void blend(Image img, int x, int y, Vec3 colour, float alpha) {
    if (x < 0 || y < 0 || x >= img.w || y >= img.h) return;
    uint8_t* p = &img.rgb[(size_t(y) * size_t(img.w) + size_t(x)) * 3];
    const float c[3] = {colour.x, colour.y, colour.z};
    for (int k = 0; k < 3; ++k) p[k] = uint8_t(std::clamp(float(p[k]) * (1.0f - alpha) + c[k] * 255.0f * alpha, 0.0f, 255.0f));
}

void add(Image img, int x, int y, Vec3 colour, float amount) {
    if (x < 0 || y < 0 || x >= img.w || y >= img.h) return;
    uint8_t* p = &img.rgb[(size_t(y) * size_t(img.w) + size_t(x)) * 3];
    const float c[3] = {colour.x, colour.y, colour.z};
    for (int k = 0; k < 3; ++k) p[k] = uint8_t(std::min(255.0f, float(p[k]) + c[k] * 255.0f * amount));
}

float rnd(uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return float(s & 0xffffffu) / 16777216.0f;
}

} // namespace

int text_width(const std::string& text, int scale) { return int(text.size()) * 6 * scale; }

int draw_text(Image img, int x, int y, const std::string& text, int scale, Vec3 colour) {
    for (int pass = 0; pass < 2; ++pass) {
        int cx = x;
        for (const char ch : text) {
            const Glyph* g = glyph(ch);
            if (g)
                for (int r = 0; r < 7; ++r)
                    for (int c = 0; c < 5; ++c) {
                        if (g->rows[r][c] != '#') continue;
                        for (int dy = 0; dy < scale; ++dy)
                            for (int dx = 0; dx < scale; ++dx) {
                                const int px = cx + c * scale + dx, py = y + r * scale + dy;
                                if (pass == 0)
                                    blend(img, px + std::max(1, scale / 2), py + std::max(1, scale / 2), {0.0f, 0.0f, 0.0f}, 0.7f);
                                else
                                    blend(img, px, py, colour, 1.0f);
                            }
                    }
            cx += 6 * scale;
        }
    }
    return text_width(text, scale);
}

void shade_rect(Image img, int x0, int y0, int x1, int y1, float alpha) {
    for (int y = std::max(0, y0); y < std::min(img.h, y1); ++y)
        for (int x = std::max(0, x0); x < std::min(img.w, x1); ++x) blend(img, x, y, {0.0f, 0.0f, 0.0f}, alpha);
}

void draw_crosshair(Image img) {
    const int cx = img.w / 2, cy = img.h / 2;
    const int s = std::max(2, img.h / 140);
    for (int d = -s * 2; d <= s * 2; ++d) {
        if (std::abs(d) < s) continue;
        blend(img, cx + d, cy, {1.0f, 1.0f, 1.0f}, 0.7f);
        blend(img, cx, cy + d, {1.0f, 1.0f, 1.0f}, 0.7f);
    }
    blend(img, cx, cy, {1.0f, 1.0f, 1.0f}, 0.8f);
}

void fade_to_black(Image img, float amount) {
    amount = std::clamp(amount, 0.0f, 1.0f);
    if (amount <= 0.0f) return;
    for (uint8_t& v : img.rgb) v = uint8_t(float(v) * (1.0f - amount));
}

bool project(const Camera& cam, int w, int h, Vec3 p, float& sx, float& sy, float& depth) {
    const Vec3 forward = normalize(cam.target - cam.position);
    const Vec3 right = normalize(cross(forward, Vec3{0.0f, 1.0f, 0.0f}));
    const Vec3 up = cross(right, forward);
    const Vec3 d = p - cam.position;
    depth = dot(d, forward);
    if (depth < 0.05f) return false;
    const float tan_half = std::tan(cam.fov_deg * 3.14159265f / 360.0f);
    const float aspect = float(w) / float(h);
    const float u = dot(d, right) / depth, v = dot(d, up) / depth;
    sx = (u / (aspect * tan_half) + 1.0f) * 0.5f * float(w);
    sy = (1.0f - v / tan_half) * 0.5f * float(h);
    return true;
}

// ---- Scythe effects ----------------------------------------------------------------------------

namespace {
constexpr float kTrailLife = 0.16f; // seconds a piece of the trail stays
}

void ScytheEffects::add_blade(Vec3 heel, Vec3 tip) { trail_.push_back({heel, tip, 0.0f}); }

void ScytheEffects::add_clippings(Vec3 at, Vec3 throw_dir, int count, Vec3 colour) {
    for (int i = 0; i < count && bits_.size() < 1500; ++i) {
        Bit b;
        b.p = at + Vec3{rnd(seed_) - 0.5f, 0.6f + rnd(seed_) * 1.2f, rnd(seed_) - 0.5f};
        b.v = throw_dir * (6.0f + 10.0f * rnd(seed_)) +
              Vec3{(rnd(seed_) - 0.5f) * 6.0f, 6.0f + 12.0f * rnd(seed_), (rnd(seed_) - 0.5f) * 6.0f};
        const float shade = 0.75f + 0.5f * rnd(seed_);
        b.colour = colour * shade;
        b.age = 0.0f;
        b.life = 0.5f + 0.6f * rnd(seed_);
        b.size = 0.10f + 0.12f * rnd(seed_);
        bits_.push_back(b);
    }
}

void ScytheEffects::update(float dt) {
    for (Sample& s : trail_) s.age += dt;
    trail_.erase(std::remove_if(trail_.begin(), trail_.end(), [](const Sample& s) { return s.age > kTrailLife; }),
                 trail_.end());
    for (Bit& b : bits_) {
        b.age += dt;
        b.v = b.v * std::exp(-2.5f * dt) + Vec3{0.0f, -30.0f * dt, 0.0f}; // air drag, gravity
        b.p = b.p + b.v * dt;
        if (b.p.y < 1.05f) {
            b.p.y = 1.05f;
            b.v = Vec3{0.0f, 0.0f, 0.0f};
        }
    }
    bits_.erase(std::remove_if(bits_.begin(), bits_.end(), [](const Bit& b) { return b.age > b.life; }), bits_.end());
}

void ScytheEffects::draw(Image img, const Camera& cam) const {
    // The trail: a ribbon between successive positions of the blade, brightest at the tip and
    // when it is new, added on top of the image like light (a streak of reflected sky).
    for (size_t i = 0; i + 1 < trail_.size(); ++i) {
        const Sample& a = trail_[i];
        const Sample& b = trail_[i + 1];
        float px[4], py[4], pd[4];
        const Vec3 pts[4] = {a.heel, a.tip, b.tip, b.heel};
        bool ok = true;
        for (int k = 0; k < 4; ++k) ok = ok && project(cam, img.w, img.h, pts[k], px[k], py[k], pd[k]);
        if (!ok) continue;
        const float fade_a = 1.0f - a.age / kTrailLife, fade_b = 1.0f - b.age / kTrailLife;
        // Two triangles; across the blade the value v goes from 0 (heel) to 1 (tip).
        const float vv[4] = {0.0f, 1.0f, 1.0f, 0.0f};
        const float ff[4] = {fade_a, fade_a, fade_b, fade_b};
        const int tris[2][3] = {{0, 1, 2}, {0, 2, 3}};
        for (const auto& t : tris) {
            const float x0 = px[t[0]], y0 = py[t[0]], x1 = px[t[1]], y1 = py[t[1]], x2 = px[t[2]], y2 = py[t[2]];
            const float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
            if (std::fabs(area) < 0.5f) continue;
            const int bx0 = std::max(0, int(std::floor(std::min({x0, x1, x2}))));
            const int bx1 = std::min(img.w - 1, int(std::ceil(std::max({x0, x1, x2}))));
            const int by0 = std::max(0, int(std::floor(std::min({y0, y1, y2}))));
            const int by1 = std::min(img.h - 1, int(std::ceil(std::max({y0, y1, y2}))));
            if (bx1 - bx0 > img.w || by1 - by0 > img.h) continue;
            for (int y = by0; y <= by1; ++y)
                for (int x = bx0; x <= bx1; ++x) {
                    const float qx = float(x) + 0.5f, qy = float(y) + 0.5f;
                    const float w0 = ((x1 - qx) * (y2 - qy) - (x2 - qx) * (y1 - qy)) / area;
                    const float w1 = ((x2 - qx) * (y0 - qy) - (x0 - qx) * (y2 - qy)) / area;
                    const float w2 = 1.0f - w0 - w1;
                    if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
                    const float v = w0 * vv[t[0]] + w1 * vv[t[1]] + w2 * vv[t[2]];
                    const float f = w0 * ff[t[0]] + w1 * ff[t[1]] + w2 * ff[t[2]];
                    const float glow = f * f * (0.08f + 0.32f * v * v);
                    add(img, x, y, Vec3{0.80f, 0.90f, 1.0f}, glow);
                }
        }
    }

    // Grass clippings: small specks, larger when near, fading at the end of their flight.
    const float tan_half = std::tan(cam.fov_deg * 3.14159265f / 360.0f);
    for (const Bit& b : bits_) {
        float sx, sy, d;
        if (!project(cam, img.w, img.h, b.p, sx, sy, d)) continue;
        const float r = std::clamp(b.size / (d * tan_half) * 0.5f * float(img.h), 0.6f, 6.0f);
        const float alpha = 0.9f * std::min(1.0f, (b.life - b.age) / 0.2f);
        const int ir = int(std::ceil(r));
        for (int dy = -ir; dy <= ir; ++dy)
            for (int dx = -ir; dx <= ir; ++dx) {
                const float e = (float(dx) * float(dx)) / (r * r) + (float(dy) * float(dy)) / (r * r * 0.35f);
                if (e > 1.0f) continue;
                blend(img, int(sx) + dx, int(sy) + dy, b.colour, alpha);
            }
    }
}
