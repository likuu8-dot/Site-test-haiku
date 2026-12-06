#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>

#include "farm.h"
#include "house.h"
#include "renderer.h"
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

    // Static farm, with the tractor as an object on top of the grid.
    World scene = make_farm_world();
    DetailGrid wheat;
    build_wheat(wheat, 0.0f, 0.0f);
    scene.detail = &wheat;
    const House house = make_barn_house(kHouseOrigin);
    mark_house_footprint(scene, house);
    const HouseObject house_object(house);
    const TractorModel tractor_model = make_tractor_model();
    Tractor tractor;
    tractor.pose = Pose{170.0f, 230.0f, 0.0f};
    TractorObject tractor_object(tractor_model);
    tractor_object.set(tractor);
    scene.objects = {&house_object, &tractor_object};

    settings.lamp_emission = 1.0f;
    settings.spot_lights = house_lights(house);

    Camera camera;
    camera.position = {300.0f, 70.0f, 40.0f};
    camera.target = {150.0f, 12.0f, 140.0f};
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
