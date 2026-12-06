#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>

#include "combine.h"
#include "corn.h"
#include "crops.h"
#include "farm.h"
#include "house.h"
#include "meadow.h"
#include "object.h"
#include "renderer.h"
#include "silo.h"
#include "tractor.h"
#include "wheat.h"
#include "world.h"

// Usage: brick_engine [width] [height] [output.ppm] [samples_per_pixel]
int main(int argc, char** argv) {
    RenderSettings settings;
    settings.spp = 128;
    std::string out_path = "farm.ppm";

    if (argc > 1) settings.width = std::atoi(argv[1]);
    if (argc > 2) settings.height = std::atoi(argv[2]);
    if (argc > 3) out_path = argv[3];
    if (argc > 4) settings.spp = std::atoi(argv[4]);
    if (settings.width <= 0 || settings.height <= 0 || settings.spp <= 0) {
        std::cerr << "Dimensiuni sau numar de esantioane invalide.\n";
        return 1;
    }

    // Static farm, with the vehicles, the house and the grain bins as objects on top of the grid.
    World scene = make_farm_world();
    DetailGrid wheat;
    build_wheat(wheat, 0.0f, 0.0f);
    scene.detail = &wheat;
    CornField corn;
    scene.corn = &corn;
    const Meadow meadow;
    scene.meadow = &meadow;
    const House house = make_barn_house(kHouseOrigin);
    mark_house_footprint(scene, house);
    const HouseObject house_object(house);
    const MicroModel door_model = make_house_door();
    const ModelObject door_object(door_model, house.origin + kDoorHinge, 0.0f);
    const SiloSite silo = make_silo_site();
    mark_silo_footprint(scene);
    const ModelObject bin_a(silo.bin, kBinPos[0]), bin_b(silo.bin, kBinPos[1]), leg(silo.leg, kLegPos);
    const TractorModel tractor_model = make_tractor_model();
    Tractor tractor;
    tractor.pose = Pose{330.0f, 360.0f, 1.5708f};
    TractorObject tractor_object(tractor_model);
    tractor_object.set(tractor);
    const CombineModel combine_model = make_combine_model();
    Combine combine;
    combine.pose = CombinePose{480.0f, 600.0f, 1.5708f};
    CombineObject combine_object(combine_model);
    combine_object.set(combine);
    const CropFields crops;
    scene.objects = {&house_object, &door_object, &bin_a, &bin_b, &leg, &tractor_object, &combine_object, &crops};

    settings.lamp_emission = 1.0f;
    settings.spot_lights = house_lights(house);

    Camera camera;
    camera.position = {600.0f, 90.0f, 380.0f};
    camera.target = {440.0f, 30.0f, 560.0f};
    camera.fov_deg = 45.0f;

    const auto t0 = std::chrono::steady_clock::now();
    const std::vector<uint8_t> rgb = render(scene, camera, settings);
    const auto t1 = std::chrono::steady_clock::now();

    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    std::cout << "Randare " << settings.width << "x" << settings.height << ", " << settings.spp
              << " spp, " << ms << " ms\n";

    if (!write_ppm(out_path, settings.width, settings.height, rgb)) {
        std::cerr << "Nu pot scrie " << out_path << "\n";
        return 1;
    }
    std::cout << "Salvat: " << out_path << "\n";
    return 0;
}
