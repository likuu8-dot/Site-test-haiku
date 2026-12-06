#pragma once

#include <vector>

#include "micromodel.h"
#include "raycast.h"
#include "renderer.h"
#include "vec3.h"
#include "world.h"

// A two-storey barn house after the "Black Barn" by Studio Bark (Suffolk, 2018): a long
// gabled house of about 8 x 20 m, with flint walls and lime mortar on the ground floor
// (bedrooms), charred cedar cladding above (open-plan kitchen, dining and living room under
// exposed scissor trusses), a dark roof, and a fully glazed south gable.
// Scale 1:5 (1 m = 8 bricks), built from 3.1 mm micro-voxels, with furniture and lamps.
// Model space: x across (0..64), y up (0 = ground), z along the house (0..160, the glazed
// gable is at z = 160, facing +z).

struct HouseLamp {
    Vec3 position;    // model space
    Vec3 intensity;   // like SpotLight::intensity
};

struct House {
    MicroModel model;
    std::vector<HouseLamp> lamps;
    Vec3 origin;      // world position of the model's (0, 0, 0)
};

// Where the house stands on the farm, east of the main path, its glass gable facing the field.
inline const Vec3 kHouseOrigin{270.0f, 1.0f, 22.0f};

House make_barn_house(Vec3 origin);

// Marks the bricks under the house as Blocker (solid for the tractor, invisible) and clears
// the grass and flowers there, so nothing grows through the floor.
void mark_house_footprint(World& world, const House& house);

// Point lights of the lamps, in world space.
std::vector<SpotLight> house_lights(const House& house);

// The house as an object traced in its own space (it only moves, it does not turn).
class HouseObject : public RayObject {
public:
    explicit HouseObject(const House& house) : house_(house) {}
    bool trace(const Ray& ray, float max_t, Hit& hit) const override;

private:
    const House& house_;
};
