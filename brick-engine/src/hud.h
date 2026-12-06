#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "renderer.h"
#include "vec3.h"

// Things drawn over the rendered image, in the viewer: text (a small built-in bitmap font,
// capital letters without diacritics), a crosshair, the fade when sleeping, and the effects of
// the scythe: the shining trail the blade leaves in the air during a stroke and the bits of
// cut grass that fly up.

struct Image {
    std::vector<uint8_t>& rgb;
    int w, h;
};

// Text with a dark shadow, scale = pixels per font dot. Returns the width in pixels.
int draw_text(Image img, int x, int y, const std::string& text, int scale, Vec3 colour);
int text_width(const std::string& text, int scale);

// A translucent dark box behind some text.
void shade_rect(Image img, int x0, int y0, int x1, int y1, float alpha);

void draw_crosshair(Image img);

// Darkens the whole image towards black (0 = unchanged, 1 = black).
void fade_to_black(Image img, float amount);

// Point of the world to a pixel of the image of a camera. False if it is behind the camera.
bool project(const Camera& cam, int w, int h, Vec3 p, float& sx, float& sy, float& depth);

class ScytheEffects {
public:
    // A position of the blade (heel and tip, world) during a stroke.
    void add_blade(Vec3 heel, Vec3 tip);
    // Bits of grass cut at a point, thrown in the direction of the stroke.
    void add_clippings(Vec3 at, Vec3 throw_dir, int count, Vec3 colour);
    void update(float dt);
    bool active() const { return !trail_.empty() || !bits_.empty(); }
    void draw(Image img, const Camera& cam) const;

private:
    struct Sample {
        Vec3 heel, tip;
        float age;
    };
    struct Bit {
        Vec3 p, v, colour;
        float age, life, size;
    };
    std::vector<Sample> trail_;
    std::vector<Bit> bits_;
    uint32_t seed_ = 12345u;
};
