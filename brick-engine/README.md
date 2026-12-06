# Brick Farm

Un motor voxel scris în C++20, fără motor extern, pentru o fermă cozy făcută din cărămizi de 2.5 cm. Include un tractor manevrabil cu W/A/S/D.

- Un rază per pixel prin grilă (traversare DDA, Amanatides & Woo).
- Iluminare progresivă: umbre moi de la soare, un bounce de lumină indirectă (culori care se reflectă și cer care luminează), ceață, tone mapping ACES.
- Imaginea se curăță în timp când camera și tractorul stau pe loc.
- Randare multithread pe rânduri de pixeli.
- Ieșire PPM (P6), sau fereastră SDL2 interactivă.
- Orizont: relief îndepărtat, cu dealuri și ceață, dincolo de fermă.
- Vegetație: copaci de foioase, pini și mesteacăni, arbuști, iarbă înaltă, stuf, pietre.
- Tractor: un tractor mare și modern în stilul unui Fendt 700 Vario, la aproximativ 1:3,5, construit din voxeli de 3 mm. Are verde închis pe caroserie, șasiu gri-negru și jante roșii. Are capotă îngustă cu grile și faruri, cabină de sticlă cu stâlpi negri și lumini de lucru pe acoperiș, aripi mari cu stopuri, eșapament vertical, oglinzi, trepte, greutate în față și sistem de prindere în trei puncte. Anvelopele au crampoane în V. Roțile se rotesc lin în funcție de distanța parcursă, iar farurile se aprind cu L.
- Grâu din voxeli mai mici: în lanul de grâu fiecare cărămidă are o grilă de 8×8×8 voxeli de 3 mm. Plantele au mărimi reale (pe baza datelor despre grâul comun): rânduri la 12,5 cm, aproximativ 430 de spice pe m², tulpini de 3 mm, înalte de 75–90 cm, spice de 8,5–10 cm cu circa 19 spiculețe, ariste de aproximativ 6 cm și câte două frunze uscate. Spicele copte se apleacă puțin, iar unele zone ale lanului sunt încă ușor verzi.
- Vânt: coroanele copacilor, tufișurile, iarba înaltă, stuful și grâul se apleacă și se leagănă, iar rafalele trec ca niște valuri peste fermă (iarba se luminează când trece rafala).
- Casă-hambar (barn house) după **Black Barn** de Studio Bark (Suffolk, Anglia), la scara 1:5, din voxeli de 3 mm. Casa are 8 × 20 m și două niveluri. Parterul are pereți de silex cu mortar de var, iar etajul e placat cu cedru carbonizat (shou sugi ban). Acoperișul e negru, din tablă fălțuită, cu patru ferestre de acoperiș, iar frontonul dinspre sud e complet vitrat. Se vede prin toate geamurile în casă: sticla lasă să treacă lumina soarelui și razele camerei, cu o reflexie slabă.
  - Parter: hol cu scară de stejar și balustradă de sticlă, două dormitoare, baie (cadă, lavoar, oglindă, WC), debara și dormitorul mare cu pat king-size, dulap și fotoliu.
  - Etaj open-space sub ferme de lemn în foarfecă: bucătărie cu corpuri verde-închis, blat alb, chiuvetă, plită și insulă cu trei scaune înalte, masă de stejar cu opt scaune, sufragerie cu canapea în L, sobă pe lemne cu foc aprins, măsuță, fotoliu, bibliotecă plină de cărți, plantă mare.
  - Covoare cu romburi și lămpi (pendule, veioze, lampadar) care chiar luminează camerele: sunt lumini punctuale, cu umbre. Tasta **H** le aprinde / stinge.
- Realism: fiecare cărămidă are o nuanță ușor diferită (pete de iarbă uscată și verde, frunze diferite de la un copac la altul, scânduri la hambar, spice aurii la grâu), nori procedurali, reflexii (apa are valuri mici, metalul, geamurile și vopseaua tractorului lucesc mai tare la unghiuri mici), dealuri cu pădure și pajiști.

Singura dependență opțională este SDL2, pentru viewer.

## Structură

| Fișier | Rol |
|---|---|
| `src/vec3.h` | Vector 3D minimal |
| `src/world.h/.cpp` | Grila de cărămizi (un `uint8_t` per celulă = material) |
| `src/raycast.h/.cpp` | Traversarea DDA: prima cărămidă lovită de o rază |
| `src/renderer.h/.cpp` | Cameră, lumină progresivă, umbre, bounce indirect, ceață, threads, PPM |
| `src/farm.h/.cpp` | Scena fermei: hambar, siloz, pomi, câmp, iaz, gard, flori |
| `src/micromodel.h/.cpp` | Modele din voxeli de 3 mm, care pot fi mutate și rotite (raza intră în spațiul modelului) |
| `src/shapes.h` | Forme pentru modelele din voxeli de 3 mm: cutii, cutii rotunjite, cilindri, sfere, bare |
| `src/house.h/.cpp` | Casa-hambar: pereți, acoperiș, ferestre, camere, mobilier, lămpi |
| `src/tractor.h/.cpp` | Tractorul: forma caroseriei și a roților, plasarea pieselor, fizica, coliziunea, faruri |
| `src/wind.h/.cpp` | Vântul: rafale, frunzișul și iarba care se mișcă |
| `src/detail.h` | Grila de voxeli mai mici (8×8×8 într-o cărămidă) |
| `src/wheat.h/.cpp` | Lanul de grâu: plantele desenate în voxeli mici, îndoite de vânt |
| `src/main.cpp` | Randare într-un fișier PPM |
| `src/viewer.cpp` | Viewer interactiv SDL2 |

Unitatea din lume este o cărămidă (2.5 cm). Ferma are 9.6 m × 2 m × 9.6 m. Tractorul are 1.55 m lungime și 0.97 m înălțime și este făcut din voxeli de 3 mm (8 pe latura unei cărămizi). Nu e scris în grila lumii: e un obiect separat, iar razele sunt mutate în spațiul lui (al caroseriei sau al fiecărei roți) și îl parcurg acolo. Așa poate fi rotit la orice unghi, fără găuri.

## Build

Linux / macOS:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/brick_engine 800 500 farm.ppm 128   # largime, inaltime, fisier, samples per pixel
./build/brick_viewer 640 360                # fereastra interactiva (necesita SDL2)
```

Windows (Developer PowerShell):

```powershell
cmake -B build
cmake --build build --config Release
.\build\Release\brick_engine.exe 800 500 farm.ppm 128
.\build\Release\brick_viewer.exe 640 360
```

## Viewer: controale

Modul implicit este **Drive**. Tab comută între Drive și Fly.

| Control | Drive (tractor) | Fly (cameră liberă) |
|---|---|---|
| W / S | accelerează / marșarier | înainte / înapoi |
| A / D | virează stânga / dreapta | stânga / dreapta |
| Space | frânează | sus |
| Shift | | jos |
| Ctrl (ținut) | | mișcare de 3 ori mai rapidă |
| Mouse | orbitează camera în jurul tractorului | privește în jur |

Global: **L** aprinde / stinge farurile, **H** aprinde / stinge lămpile din casă, **N** trece între lumina de zi, apusul de soare (golden hour) și amurg, **V** trece între calm, briză (implicit) și vânt puternic, **Esc** eliberează / recaptează mouse-ul, **Q** iese.

Când bate vântul, imaginea nu mai ajunge la 256 de eșantioane: viewer-ul face media ultimelor 8 cadre, ca mișcarea frunzelor să rămână lină. Pe calm (V) imaginea se curăță complet, ca înainte.

Tractorul se oprește la garduri și la alte obiecte solide. Florile sunt călcate, nu opresc tractorul.

Al treilea argument este un număr de cadre după care se închide, pentru teste automate: `brick_viewer 640 360 300`.

## Ce modifici ca să experimentezi

- Fermă: `make_farm_world()` în `src/farm.cpp`.
- Tractor: forma în `make_body()` și `make_wheel()` din `src/tractor.cpp` (fiecare piesă e o formă pictată peste cele de dinainte: cutii rotunjite, cilindri, bare, arcuri), mărimile în constantele de la începutul fișierului, iar punctul de start este `Pose{170, 230, 0}` în `src/viewer.cpp`.
- Casa: `make_barn_house()` în `src/house.cpp` (fiecare cameră are funcția ei: `ground_floor`, `kitchen`, `dining`, `living`), locul ei în `kHouseOrigin` din `src/house.h`, iar tiparele (silex, scânduri, covor, cărți) în `albedo_at()`.
- Vegetația și copacii: funcțiile `oak`, `pine`, `birch` și zonele rezervate în `src/farm.cpp`.
- Orizontul: `terrain_height()` în `src/renderer.cpp`.
- Lumină: presetele zilei în `lighting_for()` din `src/renderer.cpp` (direcția soarelui, culoarea, mărimea discului pentru umbre și culorile cerului).
- Ceață: `fog_density` în `RenderSettings`.
- Culori: `albedo_of()` (culoarea de bază) și `albedo_at()` (variațiile per cărămidă) în `src/renderer.cpp`.
- Luciu și reflexii: `gloss_of()`. Valurile apei: `water_normal()`. Norii: `sky()`.
- Grâul: dimensiunile plantelor (înălțime, spic, ariste, frunze) și desimea lor în `src/wheat.cpp`, iar culorile `WheatStem`, `WheatEar`, `WheatAwn`, `WheatLeaf` în `albedo_of()`.
- Vântul: direcția (`kWindDirX/Z`) și rafalele (`wind_gust()`) în `src/wind.h/.cpp`, cât de mult se apleacă frunzele și iarba în `make_wind_model()`, iar intensitățile tastei V în `wind_strengths` din `src/viewer.cpp`.
- Viteza tractorului: `step_tractor()` în `src/tractor.cpp`.
