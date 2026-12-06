# Brick Engine

Un motor de randare simplu pentru o lume de cuburi de 2.5 cm (caramizi), scris în C++20 fără niciun motor extern.

- Un rază per pixel, prin grilă (traversare DDA, Amanatides & Woo).
- Umbre directe spre soare și ambient occlusion (raze cosinus pe emisfera de deasupra suprafeței).
- Randare multithread pe rânduri de pixeli.
- Ieșire: fișier PPM (P6). Se deschide cu GIMP, IrfanView, Photoshop, sau se convertește la PNG.

## Structură

| Fișier | Rol |
|---|---|
| `src/vec3.h` | Vector 3D minimal |
| `src/world.h/.cpp` | Grila de caramizi (un `uint8_t` per celulă = material) și scena demo |
| `src/raycast.h/.cpp` | Traversarea DDA: prima caramidă lovită de o rază |
| `src/renderer.h/.cpp` | Cameră, rază primară per pixel, umbre, AO, threads, scriere PPM |
| `src/main.cpp` | Punct de intrare |

Unitatea din lume este o caramidă (2.5 cm). Constanta `kBrickCm` există în `world.h` ca referință.

## Build

Linux / macOS:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/brick_engine 800 600 render.ppm
```

Windows (Visual Studio, Developer PowerShell):

```powershell
cmake -B build
cmake --build build --config Release
.\build\Release\brick_engine.exe 800 600 render.ppm
```

Argumente: `brick_engine [lățime] [înălțime] [fișier_ieșire.ppm]`.

## Ce modifici ca să experimentezi

- Scena: `make_demo_world()` în `src/world.cpp`.
- Camera: `camera.position`, `camera.target`, `camera.fov_deg` în `src/main.cpp`.
- Calitatea AO: `ao_samples`, `ao_radius`, `ao_strength` în `RenderSettings`.
- Culorile: `albedo_of()` în `src/renderer.cpp`.
