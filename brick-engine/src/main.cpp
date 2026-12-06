#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>

#include "renderer.h"
#include "world.h"

// Usage: brick_engine [width] [height] [output.ppm]
int main(int argc, char** argv) {
    RenderSettings settings;
    std::string out_path = "render.ppm";

    if (argc > 1) settings.width = std::atoi(argv[1]);
    if (argc > 2) settings.height = std::atoi(argv[2]);
    if (argc > 3) out_path = argv[3];
    if (settings.width <= 0 || settings.height <= 0) {
        std::cerr << "Dimensiuni invalide.\n";
        return 1;
    }

    const World world = make_demo_world();

    Camera camera;
    camera.position = {4.0f, 16.0f, -18.0f};
    camera.target = {24.0f, 3.0f, 24.0f};
    camera.fov_deg = 45.0f;

    const auto t0 = std::chrono::steady_clock::now();
    const std::vector<uint8_t> rgb = render(world, camera, settings);
    const auto t1 = std::chrono::steady_clock::now();

    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    std::cout << "Randare " << settings.width << "x" << settings.height << " in " << ms << " ms\n";

    if (!write_ppm(out_path, settings.width, settings.height, rgb)) {
        std::cerr << "Nu pot scrie " << out_path << "\n";
        return 1;
    }
    std::cout << "Salvat: " << out_path << "\n";
    return 0;
}
