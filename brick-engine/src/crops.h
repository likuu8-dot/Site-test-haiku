#pragma once

#include <cstdint>
#include <vector>

#include "micromodel.h"
#include "raycast.h"
#include "world.h"

// Vegetable and fruit fields, at real size, built from micro-voxels of 3.9 mm (models in units
// of 3.125 cm, a quarter of a brick):
//
//   Pumpkins grow on the ground: each plant sends out 2-4 hollow, ridged vines 2-3.5 m long that
//   lie on the soil. At the nodes stand big lobed leaves (28-34 cm) on petioles 30-45 cm tall,
//   curling tendrils, yellow bell flowers, and here and there a ribbed orange pumpkin of
//   34-48 cm with a woody five-sided stem. Plants 1.8 m apart.
//   Strawberries grow as low plants (20-25 cm) in rows on straw: a crown with 11-16 leaves of
//   three toothed leaflets on hairy petioles, white flowers with a yellow centre, berries of
//   3-4 cm, red with yellow seeds and a green calyx (some still white-green), and runners with a
//   young plant at the end. Rows 1 m apart, a plant every 30 cm.
//   Cucumbers climb a trellis: posts every 2.5 m, white netting up to 1.85 m and a top wire, a
//   plant every 40 cm. The stems wind up the net and hold on with tendrils; leaves of 16-20 cm
//   with pointed lobes, small yellow flowers, and dark green cucumbers of 19-25 cm with pale
//   stripes and warts hanging among the leaves. The rows stand on black mulch film.
//
// The plants are not written into the grid. They are pieces (leaves, vine segments, fruit,
// whole small plants) placed many times over the fields, each turned to its own angle, and
// traced in their own space, with a grid of cells to find the pieces near a ray.

enum class Crop { Pumpkin, Strawberry, Cucumber };

struct CropFieldDef {
    Crop crop;
    int x0, z0, x1, z1; // the field is [x0, x1) x [z0, z1), in bricks
};

inline constexpr CropFieldDef kCropFields[5] = {
    {Crop::Pumpkin, 664, 72, 796, 222},
    {Crop::Strawberry, 812, 72, 944, 222},
    {Crop::Cucumber, 664, 244, 796, 398},
    {Crop::Strawberry, 812, 244, 944, 398},
    {Crop::Pumpkin, 300, 72, 436, 280},
};

// Soil of the fields: tilled earth, straw under the strawberries, black film under the
// cucumbers, and the trellis posts as Blocker so that nobody walks through them.
void prepare_crop_ground(World& world);

class CropFields : public RayObject {
public:
    CropFields(); // builds the models and plants the fields (about a second)
    bool trace(const Ray& ray, float max_t, Hit& hit) const override;
    size_t piece_count() const { return inst_.size(); }

    struct Counts {
        int pumpkins = 0, plants = 0;
    };
    Counts counts() const { return counts_; }

private:
    struct Inst {
        uint16_t model;
        float x, y, z; // world position of the model origin
        float c, s;    // cos and sin of its heading
    };
    void add(int model, float x, float z, float yaw, float y = 1.0f);
    void build_grid();

    std::vector<MicroModel> models_;
    std::vector<float> radius_, top_; // per model, world bricks
    std::vector<Inst> inst_;
    Counts counts_;

    static constexpr int kCell = 4; // bricks
    int gx0_ = 0, gz0_ = 0, gnx_ = 0, gnz_ = 0;
    float ytop_ = 1.0f;
    std::vector<uint32_t> cell_start_, cell_items_;
    std::vector<float> cell_top_;
};
