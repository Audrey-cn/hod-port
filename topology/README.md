# P19 static stage topology

The full target uses topology.cpp and floors.cpp. The static test compiles just topology.cpp. They need C++20 and the standard library. Host tests use source data from `STAGE`. The optional reference comparison uses Python, Unicorn, pyelftools and the P14 artifact selected by `tests/reference.py` via the P14 environment variable.

```sh
clang++ -std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined topology.cpp tests/test.cpp -o .test
./.test
clang++ -std=c++20 -O2 topology.cpp tests/probe.cpp -o .probe
python3 -B tests/oracle.py ./.probe
```

The terrain input is big-endian. Each 16×16 cell has a room id followed by its physical type. Count-prefixed adjacency lists precede the grid. The world origin is top left. Bounds are half open. Spawn slots match the signed halfwords loaded in 82378650 and 8245C990. The low bit of packed X is the initial facing flag.

The static probes follow 823C31D8 and the signed floor and ceiling corrections of 823C2D80 and 823C29C8. The optional comparison executes P14 ARM64 against a synthetic cell surrounded by empty space with a null dynamic hit handle. It checks all 256 points of all 36 observed types, including skip-one-way mode, plus landing and wall queries. Terrain::move is a new swept controller with centre-foot ramp following. The caller supplies gravity. Movement behavior, actor-specific overrides, dynamic platforms, breakable walls, fluid and ladder behavior are outside that reference comparison. Flat ledges are droppable. The low-level skipOneWay probe also skips ramps, matching the original routine.

Host tests enumerate six hit grids with 223184 cells and 14 set files with 64 spawn slots. Chapter one's first spawn is (400,2336) with supporting ground at y=2352. Room 47 is [240,1008) × [2176,2368) and leads to room 41. The right ascent starts at x=928 and meets the 2320 landing at x=959. A one-way platform covers x=288..351 at y=1552.

## Independent motion check

Run `python3 -B tests/soma_motion.py` with the local P14 APK (optional `P14_APK`). The script verifies the SHA-256 of the ARM64 player module and resolves the guest entry points from its relocation table. It uses deliberately varied synthetic speed, acceleration, equipment and tuning values. The executable code comes from P14. Original tuning pages were unavailable in the already mapped data, so numeric movement defaults still require calibration.

* 830A7E40 in the normal medium updates position from the previous velocity, then updates velocity from acceleration. It caps downward speed and clears vertical acceleration on overflow. Ninety combinations passed. This test ends before status counters.
* 830AB410 combines movement base +316 with stat fields +388 and +392 then applies direction. 830A00F8 loads the base from 0x830922AC. Eight synthetic tests passed.
* 830AD858 and 830ADC60 select separate impulses from state +28 and +36, both taking actor gravity +708. Eight synthetic tests passed. 830AD560 loads the two impulses from 0x830921D0 and 0x830921D8. The speed cap comes from 0x83092268.
* 830AC938 and 830ACD18 construct a speed and acceleration pair from base speed and modifiers +400 or +396. The tuning pairs start at 0x830921F0 and 0x83092204 respectively. Eight synthetic tests passed before virtual dispatch. Specific action labels still require verification.
* The local upstream source at `../../port8/latest/src/framerate_fixes.cpp` documents seconds scaled to 60 Hz. This is evidence for a nominal time base, independent of any particular measured P14 frame duration.

## P19b first-chapter moving platforms

Link `floors.cpp` with `topology.cpp` and `../base/stage.cpp`. The actor sheet comes from `export_floors.py GAME_DATA/data PRIVATE_OUTPUT`. The importer verifies each frame's OPD collision extent for every type used by Chapter 1. The app draws the original art at each platform's top centre.

The normal and hard chapter variants each have twelve moveFloor objects. Eleven have a rail and one is fixed. 8239BEB8 decodes the five-word prefix and pairs of signed path coordinates. 8239CA60 advances to the next target. 8239C2D0 budgets absolute speed times elapsed seconds and consumes any remainder at the next segment. 8239C178 chooses a one-way dynamic collision bit for the Chapter 1 records. 8239CB00 uses an external size table that was unavailable in the offline image. The implementation uses the original frame collision boxes, 32×16 or 48×16. The first reachable lift travels from (1184,2200) to (1184,2304) and back at 40 pixels/s. Its period is 312 ticks at 60 Hz. The carry and landing controller is a native implementation. Switch-triggered platforms, other chapters' types, and exact original behavior on crushing are unverified.

```sh
clang++ -std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined topology.cpp floors.cpp ../base/stage.cpp tests/floors.cpp -o .floor-test
./.floor-test
clang++ -std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined topology.cpp floors.cpp ../base/stage.cpp ../actors/ambient.cpp tests/route.cpp -o .route
./.route
python3 -B tests/floor_reference.py
```

The offline reference runs P14's actual ARM64 placement parser, platform initializer and target selector. A bounded allocation stub supplies point storage. Normal and hard files in both modes cover 48 initializations and 192 target selections. That comparison excludes per-tick displacement and actual rider physics. Native tests separately exercise multi-segment movement, two complete vertical cycles, horizontal carry, jumping up through the surface and dropping through. The input-only host replay uses the integrated P19 runtime and leaves enemies enabled. At tick 475 the player has walked from room 47 into room 41. At 624 they are aboard the lift at y=2200. They land at y=2144 and y=2048, reach room 33 at tick 822 with 303 HP and enter room 38 at tick 937. This verifies one playable route. Other exits and live Android controls remain untested by this replay.
