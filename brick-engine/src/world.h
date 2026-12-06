#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// One brick is a 12.5 cm cube (8 bricks = 1 m). World coordinates are in brick units.
// Everything in the world is at its real size: the house, the vehicles, the plants, the trees.
inline constexpr float kBrickCm = 12.5f;
inline constexpr float kBricksPerMeter = 8.0f;

enum : uint8_t {
    Empty = 0,
    Grass,
    Dirt,
    Sand,
    Stone,
    Water,
    Wood,
    Leaves,
    BarnRed,
    Roof,
    Plank,       // white painted wood
    Glass,
    Metal,
    Hay,
    Wheat,       // volume of the wheat field: its plants are micro-voxels (see detail.h)
    FlowerPink,
    FlowerYellow,
    FlowerWhite,
    TractorPaint, // body paint of the tractor (green)
    Tire,
    Rim,          // wheel rims (red)
    Headlight,
    Brick,
    TallGrass,
    PineLeaves,
    WheatStem,   // parts of the wheat plants, drawn with micro-voxels
    WheatEar,
    WheatAwn,
    WheatLeaf,
    Chassis,      // dark grey frame, axles and linkage
    BlackTrim,    // black cab posts, mirrors, steps
    // The barn house and its furniture.
    Flint,        // flint walls with lime mortar
    CharredWood,  // charred cedar boards (shou sugi ban)
    RoofMetal,    // dark standing-seam roof
    ClearGlass,   // window glass that light and rays pass through
    Plaster,      // white walls and ceilings
    Oak,          // oak floors and furniture
    Fabric,       // grey sofa fabric
    FabricLight,  // white bedding
    FabricAccent, // ochre cushions and throws
    Rug,          // patterned wool rug
    KitchenUnit,  // dark green kitchen fronts
    Worktop,      // pale stone worktops and tiles
    Ceramic,      // white bath, basin, pots
    LampGlow,     // light bulbs
    LampShade,    // fabric and opal shades, glowing when the lamps are on
    FireGlow,     // flames behind the stove door
    Books,        // rows of book spines
    Blocker,      // invisible, solid for the tractor: marks where objects stand
    // Corn field, grain bins, combine, people.
    Corn,         // volume of the corn field: its plants are micro-voxels (see corn.h)
    CornStalk, CornLeaf, CornHusk, CornTassel,
    CornGrain,    // shelled corn in the combine's tank and the falling stream
    BinSteel,     // galvanized corrugated steel
    Concrete,
    Gravel,
    CombineGreen, CombineYellow,
    Skin, Denim, Shirt,
    // The farmer (character.h).
    Hair,         // dark brown hair, beard and eyebrows
    EyeWhite, Iris,
    Lips,
    Leather,      // boots, belt, watch strap
    Stitch,       // tan thread of seams and laces
    Canvas,       // the cap
    // Vegetable and fruit fields (crops.h).
    PlantLeaf,    // pumpkin and cucumber leaves
    LeafVein,     // their pale veins and the silvery mottling of pumpkin leaves
    PlantStem,    // green stems, vines, petioles, tendrils
    PumpkinRind, PumpkinStem,
    Strawberry,   // ripe berry
    StrawberryPale, // unripe, whitish green berry
    Achene,       // the yellow seeds on a strawberry
    StrawberryLeaf,
    Cucumber, CucumberPale, // dark green skin; pale stripes and warts
    TrellisNet,   // white plastic netting of the cucumber trellis
    Straw,        // straw mulch between the strawberry rows
    // The scythe (scythe.h) and what it leaves behind.
    ScytheSteel,  // the blade: dark, blued steel
    ScytheEdge,   // the honed edge, bright bare steel
    AshWood,      // the snath and its grips (ash)
    Stubble,      // mown grass: short stubble (micro-voxels, see meadow.h)
    Swath,        // cut grass lying in a row (micro-voxels)
    CutGrass,     // blades of fresh cut grass in a swath
    MaterialCount,
};

// Dense 3D grid of bricks. Each cell stores a material id (0 = empty).
// Layout: x is the fastest axis, then z, then y. y is "up".
class DetailGrid;
class CornField;
class Meadow;
class RayObject;

class World {
public:
    // Micro-voxels for the Wheat bricks. Without it, Wheat bricks are drawn as solid bricks.
    const DetailGrid* detail = nullptr;
    // Micro-voxels for the Corn bricks.
    const CornField* corn = nullptr;
    // Grass blades and flowers for the TallGrass and Flower bricks.
    const Meadow* meadow = nullptr;
    // Objects traced in their own space on top of the grid, such as the tractor and the house.
    std::vector<const RayObject*> objects;

    World(int nx, int ny, int nz);

    int nx() const { return nx_; }
    int ny() const { return ny_; }
    int nz() const { return nz_; }

    bool inside(int x, int y, int z) const;
    uint8_t get(int x, int y, int z) const;          // Empty outside the grid
    void set(int x, int y, int z, uint8_t material); // ignored outside the grid
    void fill_box(int x0, int y0, int z0, int x1, int y1, int z1, uint8_t material); // inclusive

    // The grid in chunks of 8 x 8 x 8 bricks: rays skip the chunks with nothing in them.
    static constexpr int kChunkShift = 3;
    bool chunk_empty(int cx, int cy, int cz) const {
        return chunk_count_[(size_t(cy) * size_t(cnz_) + size_t(cz)) * size_t(cnx_) + size_t(cx)] == 0;
    }

private:
    int nx_, ny_, nz_;
    int cnx_, cny_, cnz_;
    std::vector<uint8_t> cells_;
    std::vector<uint16_t> chunk_count_; // non-empty cells per chunk
};
