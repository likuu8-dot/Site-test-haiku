# Brick Farm

Un motor voxel scris în C++20, fără motor extern, pentru o fermă la **mărime reală**: o cărămidă are 12,5 cm (8 cărămizi = 1 m), iar lumea are 128 m × 16 m × 128 m. Toate obiectele au proporțiile lor reale: omul din cabină, tractorul, combina, casa și silozurile.

Poți coborî din vehicul și merge **pe jos**, cu un fermier făcut din voxeli de 4 mm. Poți conduce o **combină de porumb**: pornești hederul, culegi porumbul din lan, se umple buncărul, apoi duci combina la siloz și descarci boabele în groapa elevatorului. Poți conduce și un tractor.

- O rază per pixel prin grilă (traversare DDA, Amanatides & Woo), care sare peste blocurile goale de 8×8×8 cărămizi.
- Iluminare progresivă: umbre moi de la soare, un bounce de lumină indirectă, ceață, tone mapping ACES. Imaginea se curăță în timp cât camera și scena stau pe loc.
- Randare multithread. Ieșire PPM (P6) sau fereastră SDL2 interactivă.
- Voxeli mici: obiectele detaliate sunt făcute din micro-voxeli (8×8×8 într-o cărămidă sau mai fini), nu din cărămizi întregi.

## Ce e în lume

- **Combina** (`src/combine.cpp`): o combină mare și modernă de porumb, clasa de ~470 CP și buncăr de 14,1 m³, cu heder de porumb pe 8 rânduri la 76 cm (6,1 m lățime). E construită din micro-voxeli de 7,8 mm, la mărime reală:
  - roți motrice de 2,05 m, roți de direcție spate de 1,63 m, ampatament de 3,9 m, 9 m lungime fără heder, acoperișul cabinei la 4,1 m;
  - caroserie verde cu panouri și dungă galbenă, jante galbene, anvelope cu crampoane în V;
  - cabină de sticlă cu stâlpi negri, scaun, volan, consolă cu ecran și **un șofer** (de aici se vede scara: omul e cât un om);
  - lumini de lucru pe acoperiș, girofar, oglinzi, platformă cu balustradă și scară până la sol;
  - camera de alimentare înclinată, hederul cu 9 vârfuri ascuțite, punțile rândurilor cu fante, valțuri de tulpini, lanțuri de adunare și melcul transversal care se rotește când combina e pornită;
  - buncăr cu extensii rabatate, iar boabele din el urcă pe măsură ce se umple;
  - melcul de descărcare pivotează spre stânga, iar din burlan curge un jet de boabe;
  - motor cu grile, sită rotativă pe stânga, eșapament, tocător de paie și stopuri.
- **Fermierul** (`src/character.cpp`): un om de 1,80 m, din micro-voxeli de 3,9 mm, cu proporții reale (șoldurile la 0,92 m, genunchii la 0,50 m, umerii la 1,47 m, brațul de 33 cm, antebrațul de 27 cm, palma de 19 cm, talpa de 27 cm):
  - față cu ochi (albul ochiului, iris albastru, pupilă), pleoape, sprâncene, nas cu nări, buze, urechi, barbă scurtă și mustață, păr scurt sub șapcă;
  - șapcă din șase clini cu cusături, cozoroc curbat și nasture în vârf;
  - cămașă de flanel în carouri, cu guler, nasturi, două buzunare cu clapă și mânecile suflecate;
  - blugi cu țesătură în diagonală, cusături, prohab, nituri, buzunare în față și în spate și tivul strâns pe bocanci;
  - curea de piele cu cataramă și găici;
  - mâini cu degete și degetul mare, ceas cu curea de piele pe mâna stângă;
  - bocanci de lucru cu șireturi, capse, cusătură la vârf, talpă de cauciuc cu profil și toc.

  Corpul are încheieturi (șolduri, genunchi, glezne, umeri, coate). Când merge, picioarele, brațele și șoldurile se mișcă ca la mersul real; când aleargă, se apleacă în față și îndoaie mai mult coatele.
- **Cinci câmpuri de legume și fructe** (`src/crops.cpp`), toate din micro-voxeli de 3,9 mm, la mărime reală:
  - **2 câmpuri de dovleci** (16,5 m × 18,75 m în nord-est și 17 m × 26 m în nord-vest): dovlecii cresc pe pământ. Fiecare plantă (la 1,8 m una de alta) întinde 2–4 vrejuri de 2–3,5 m, goale și cu muchii, care stau pe sol. Din noduri ies frunze mari, lobate, de 28–34 cm, cu nervuri și pete argintii, pe pețioli de 30–45 cm, cârcei răsuciți și flori galbene în formă de clopot. Dovlecii au 34–48 cm, sunt turtiți, cu coaste adânci, și au codița lemnoasă cu cinci muchii.
  - **2 câmpuri de căpșuni** (16,5 m × 18,75 m și 16,5 m × 19,25 m): tufe joase de 20–25 cm pe straturi acoperite cu paie, cu rânduri la 1 m și câte o tufă la 30 cm. Fiecare tufă are 11–16 frunze din trei foliole dințate, flori albe cu mijloc galben și căpșuni de 3–4 cm, roșii, cu semințe galbene pe coajă și caliciu verde (unele încă albe-verzi), plus stoloni cu o plantă tânără la capăt.
  - **1 câmp de castraveți pe spalier** (16,5 m × 19,25 m): stâlpi la 2,5 m, plasă albă până la 1,85 m și o sârmă sus, câte o plantă la 40 cm. Vrejurile urcă pe plasă și se prind cu cârcei. Frunzele au 16–20 cm și lobi ascuțiți, florile sunt mici și galbene, iar castraveții, de 19–25 cm, verzi închis, cu dungi deschise și negi, atârnă printre frunze. Rândurile stau pe folie neagră.
- **Lanul de porumb** (`src/corn.cpp`): 56 m × 64 m, rânduri la 75 cm, plante de 2,3–2,7 m cu 8–10 frunze, știuleți în pănuși și spic în vârf. Unde trece combina rămân miriștea (cotoare de 20–35 cm) și resturi de plante.
- **Silozurile** (`src/silo.cpp`): două silozuri de oțel ondulat de 9,1 m diametru (stil fermă americană, aproximativ 640 m³ fiecare), cu inele, acoperiș la 30° cu nervuri, guler și capac de umplere, ventilatoare, rigidizări verticale, scară cu cușcă, trepte pe acoperiș, ușă de inspecție și ventilator de aerare. Între ele stă un elevator cu cupe de 20 m, cu groapă de descărcare (grătar într-o platformă de beton), conducte până în vârful silozurilor și cabluri de ancorare.
- **Tractorul** (`src/tractor.cpp`): un tractor mare și modern în stilul unui Fendt 700 Vario, verde, cu jante roșii și cabină de sticlă.
- **Casa-hambar** (`src/house.cpp`) după **Black Barn** de Studio Bark: parter din silex și etaj placat cu cedru carbonizat, acoperiș negru, frontonul vitrat, interior mobilat cu lămpi care chiar luminează.
- Lanul de grâu, din micro-voxeli, cu plante mișcate de vânt.
- Pajiște cu iarbă înaltă și flori, copaci de foioase, pini, mesteceni, iaz, hambar, pășune cu gard, baloți de fân, drumuri de pietriș.
- Vânt: coroanele, iarba și grâul se leagănă, iar rafalele trec ca niște valuri.

Singura dependență opțională este SDL2, pentru viewer.

## Build

Linux / macOS:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/brick_engine 800 500 farm.ppm 128   # latime, inaltime, fisier, samples per pixel
./build/brick_viewer 960 540                # fereastra interactiva (necesita SDL2)
```

Windows (Developer PowerShell):

```powershell
cmake -B build
cmake --build build --config Release
.\build\Release\brick_engine.exe 800 500 farm.ppm 128
.\build\Release\brick_viewer.exe 960 540
```

## Cum se joacă

Pornești în combină, pe aleea de pietriș de lângă silozuri, cu fața spre lanul de porumb.

1. Apasă **E** ca să pornești combina (hederul și treieratul). Melcul hederului începe să se rotească.
2. Condu cu **W A S D** prin lan. Tot porumbul din fața hederului e cules, iar în urmă rămâne miriștea. Cu combina pornită, viteza maximă e de 8 km/h, ca la recoltat. Cu ea oprită, pe drum, merge până la 25 km/h.
3. Titlul ferestrei arată cât e de plin buncărul (din 14,1 m³). Când se umple, combina nu mai culege și îți spune să mergi la siloz.
4. Du combina pe alee, lângă elevator, cu **partea stângă spre groapa cu grătar** (de exemplu, mergând spre nord pe alee).
5. Apasă **U**: melcul de descărcare iese spre stânga (în circa 5 s). Mergi încet până când burlanul ajunge deasupra grătarului. Titlul îți arată distanța până la groapă. Boabele încep să curgă și trec în siloz.
6. Apasă din nou **U** ca să strângi melcul, apoi **E** ca să pornești iar la recoltat.

### Pe jos

Apasă **F** ca să cobori din combină sau din tractor: fermierul apare lângă vehicul, pe partea stângă. **W / S** merg înainte și înapoi, **A / D** îl întorc, iar **Shift** ținut îl face să alerge (1,4 m/s la mers, 3,3 m/s la alergat). **F** lângă combină (la scara ei) sau lângă tractor, la cel mult 5 m, te urcă înapoi.

Fermierul se oprește în pereți, copaci, garduri, silozuri și vehicule și nu intră în iaz. Prin porumb, grâu și iarbă trece.

Roțile din spate virează, ca la o combină reală, așa că spatele mașinii se mișcă în lateral când virezi.

## Viewer: controale

**Tab** comută între modul Drive și modul Fly. **C** schimbă vehiculul între combină și tractor. **F** coboară din vehicul și urcă înapoi.

| Control | Drive (combină / tractor) | Fly (cameră liberă) |
|---|---|---|
| W / S | accelerează / marșarier | înainte / înapoi |
| A / D | virează stânga / dreapta | stânga / dreapta |
| Space | frânează | sus |
| Shift | aleargă (pe jos) | jos |
| Ctrl (ținut) | | mișcare de 3 ori mai rapidă |
| Mouse | orbitează camera în jurul vehiculului | privește în jur |
| E | pornește / oprește combina | |
| U | scoate / strânge melcul de descărcare | |

Global: **L** aprinde / stinge farurile tractorului și luminile de lucru ale combinei, **H** aprinde / stinge lămpile din casă, **N** trece între zi, apus (golden hour) și amurg, **V** trece între calm, briză și vânt puternic, **Esc** eliberează / recaptează mouse-ul, **Q** iese.

Vehiculele se opresc în copaci, garduri, clădiri și silozuri. Porumbul, grâul, iarba și florile nu le opresc.

Al treilea argument este un număr de cadre după care viewer-ul se închide, pentru teste automate: `brick_viewer 640 360 300`.

## Simplificări față de realitate

- **Recolta e de 6 ori mai mare decât în realitate.** Un lan bun dă aproximativ 11 t/ha, adică circa 1,5 litri de boabe pe m². Cu atât, buncărul de 14,1 m³ s-ar umple după aproape 1 ha, iar lanul din joc are doar 0,36 ha. În joc se umple după aproximativ 1500 m² (4–5 treceri prin lan).
- **Descărcarea e de 3 ori mai rapidă:** circa 35 s pentru un buncăr plin, față de aproximativ 105 s la o combină reală.
- Boabele din buncăr sunt o suprafață plană care urcă (nu un con de boabe), iar jetul care cade din burlan e static.
- Interiorul combinei (sita, rotorul, curățirea) nu e modelat: se văd doar caroseria și ce e la exterior.
- Fermierul nu urcă scările și nu intră în casă (casa e marcată ca obstacol). Pe jos, vehiculele sunt ocolite ca niște cercuri, nu după forma lor exactă.
- Legumele și fructele sunt statice: nu cresc, nu se culeg și nu se mișcă în vânt. Vehiculele și fermierul trec prin plante; doar stâlpii spalierului de castraveți sunt obstacole.
- Frunzele sunt foi subțiri din micro-voxeli, așa că, privite de aproape și din unghi, se văd „trepte” fine pe suprafața lor.
- Modelele sunt făcute după combine, silozuri și tractoare reale, dar fără logo-uri sau nume de mărci.

## Structură

| Fișier | Rol |
|---|---|
| `src/vec3.h` | Vector 3D minimal |
| `src/world.h/.cpp` | Grila de cărămizi (un `uint8_t` per celulă = material), cu numărătoare pe blocuri de 8³ |
| `src/raycast.h/.cpp` | Traversarea DDA: prima cărămidă lovită de o rază |
| `src/renderer.h/.cpp` | Cameră, lumină progresivă, umbre, bounce indirect, ceață, culori, threads, PPM |
| `src/farm.h/.cpp` | Scena fermei și planul ei (drumuri, hambar, iaz, gard, copaci, iarbă, flori) |
| `src/micromodel.h/.cpp` | Modele din micro-voxeli care pot fi mutate și rotite (raza intră în spațiul modelului) |
| `src/shapes.h` | Forme pentru modele: cutii, cutii rotunjite, cilindri, sfere, bare |
| `src/object.h` | Un model așezat în lume: poziție, rotație, scară |
| `src/tile.h` | Plăci repetate de micro-voxeli (pentru lanul de porumb și pajiște) |
| `src/combine.h/.cpp` | Combina: modelul, fizica, recoltarea, descărcarea, luminile |
| `src/character.h/.cpp` | Fermierul: corpul, hainele, fața, încheieturile, mersul și coliziunea |
| `src/crops.h/.cpp` | Câmpurile de dovleci, căpșuni și castraveți: plantele, fructele, spalierul și solul |
| `src/corn.h/.cpp` | Lanul de porumb: plantele, miriștea și ce s-a recoltat |
| `src/silo.h/.cpp` | Silozurile și elevatorul cu groapa de descărcare |
| `src/tractor.h/.cpp` | Tractorul: caroseria, roțile, fizica, coliziunea, farurile |
| `src/house.h/.cpp` | Casa-hambar: pereți, acoperiș, ferestre, camere, mobilier, lămpi |
| `src/meadow.h/.cpp` | Firele de iarbă și florile din micro-voxeli |
| `src/wind.h/.cpp` | Vântul: rafale, frunzișul și iarba care se mișcă |
| `src/detail.h` | Grila de micro-voxeli a lanului de grâu |
| `src/wheat.h/.cpp` | Lanul de grâu |
| `src/main.cpp` | Randare într-un fișier PPM |
| `src/viewer.cpp` | Viewer interactiv SDL2 |

## Ce modifici ca să experimentezi

- Planul fermei: comentariul din `src/farm.h` și `make_farm_world()` din `src/farm.cpp`.
- Combina: forma în `make_body()` (`chassis_and_body`, `grain_tank`, `cab`, `feeder_house`, `header`) din `src/combine.cpp`. Vitezele, recolta (`0.00153f * 6.0f`) și debitul de descărcare (`0.4f`) sunt în `step_combine()`, iar locul de start în `src/viewer.cpp`.
- Fermierul: `make_torso()`, `make_head()` și celelalte părți din `src/character.cpp`, iar mersul în `CharacterObject::set()` (amplitudinea pașilor, îndoirea genunchilor, balansul brațelor). Carourile cămășii și țesătura blugilor sunt în `albedo_at()` din `src/renderer.cpp`.
- Dovlecii, căpșunii și castraveții: pozițiile câmpurilor în `kCropFields` din `src/crops.h`, iar plantele în `make_pumpkin()`, `make_strawberry()` și `make_cucumber()` din `src/crops.cpp`.
- Porumbul: `src/corn.cpp` (desimea, înălțimea, frunzele, știuleții, miriștea).
- Silozurile: `make_silo_site()` în `src/silo.cpp`, iar pozițiile lor în `src/silo.h`.
- Tractorul: `make_body()` și `make_wheel()` din `src/tractor.cpp`, iar viteza în `step_tractor()`.
- Casa: `make_barn_house()` în `src/house.cpp`, iar locul ei în `kHouseOrigin` din `src/house.h`.
- Lumina: `lighting_for()` din `src/renderer.cpp`. Culorile: `albedo_of()` și `albedo_at()`. Luciul: `gloss_of()`.
- Vântul: `src/wind.h/.cpp`, iar intensitățile tastei V în `wind_strengths` din `src/viewer.cpp`.
