# Brick Engine

Un motor de randare simplu pentru o lume de cuburi de 2.5 cm (caramizi), scris în C++20 fără niciun motor extern. Singura dependență opțională este SDL2, pentru viewer-ul interactiv.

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
| `src/main.cpp` | Punct de intrare pentru randarea în PPM |
| `src/viewer.cpp` | Viewer interactiv SDL2: cameră de tip „zbor”, mouse și taste |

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

## Viewer interactiv (SDL2)

`brick_viewer` deschide o fereastră și te lasă să zbori prin scenă. Se construiește doar dacă SDL2 este găsit de CMake (`libsdl2-dev` pe Linux, SDL2 pe Windows).

```bash
./build/brick_viewer 640 360
```

| Control | Acțiune |
|---|---|
| W / A / S / D | mișcare pe orizontală, față de direcția privirii |
| Space / Shift | sus / jos |
| Ctrl (ținut) | mișcare de 3 ori mai rapidă |
| Mouse | privire (mouse-ul este capturat implicit) |
| Esc | eliberează / recaptează mouse-ul |
| Q | ieșire |

Imaginea se re-randează doar când te miști. Titlul ferestrei arată timpul de randare. Viewer-ul folosește 8 raze AO per pixel, ca să rămână fluid; `PPM` (`brick_engine`) folosește 12.

Al treilea argument este un număr de cadre după care se închide (folosit pentru teste automate): `brick_viewer 640 360 300`.

## Ce modifici ca să experimentezi

- Scena: `make_demo_world()` în `src/world.cpp`.
- Camera: `camera.position`, `camera.target`, `camera.fov_deg` în `src/main.cpp`.
- Calitatea AO: `ao_samples`, `ao_radius`, `ao_strength` în `RenderSettings`.
- Culorile: `albedo_of()` în `src/renderer.cpp`.
