# Gravel Circuit championship

Qualify in the selected car, then clear each of the six tiers. A finish earns a bronze medal. A finish within the event target earns silver, or gold for first place. Solo licenses require the qualifying and event time limits. The preview knockout still drops the last active car at fixed intervals. Drivers eliminated after at least one checkpoint can take bronze.

| Tier | Rounds | Driving emphasis |
|---|---:|---|
| Club Racing | 1–6 | Brake markers, weight transfer, sprint and banked circuit |
| Gravel Stages | 7–12 | Separate outbound and return legs, flying and standing starts |
| Forest and Snow | 13–18 | Camber, trail braking, snow, timed rain and night |
| Factory Challenge | 19–24 | Split grip, pressure, heat, wear and pit service |
| High Country | 25–30 | Climbing, descent braking, gearing and handicap pursuit |
| Ember Finals | 31–36 | Elimination, timed rally, rallycross, endurance and night finale |

## Classification and the garage

Scores use the ordered swept gates and interpolated crossing times. Qualifying sets a grid slot for the current car. Stage drivers start six seconds apart and rank by elapsed time with penalties. In a pursuit, release slots are 1.2 seconds apart and the order includes the delay. Flying sessions start at 12 m/s with wheel speed matched to travel.

The two rallycross events have three and two heats. A finisher receives field size minus zero-based position points. Lowest summed elapsed time breaks a points tie. Standalone race medals use the final classification. New medals add 35 credits per point of improvement. Time trials open on a course after the first medal there. The last clearance opens the credits.

Endurance entrants must service once. Enter the marked right-hand pit box at under 2.1 m/s and hold Service for three seconds. Service replenishes fuel and resets damage, temperature and tire wear. Garage repairs charge 180 credits per unit of damage, rounded up. Refueling costs 0.8 credits per litre rounded up. A stalled or wrecked entrant can recover up to six times at five seconds per recovery. Restarting an unfinished race starts at the last saved condition and keeps qualification. A failed result saves wear-related damage and fuel consumption so garage decisions matter at retry.

Driving Guide opens a practice run with corner prompts. Press T for tire load and slip, V to change the camera and Esc to pause. Use Replay after the results to follow the same quantized inputs and view telemetry. Local time-trial ghosts have their own verified input stream and play in an isolated simulation. Settings expose remappable keys, analog dead zone, large HUD, visual effects, camera shake and wheel-axis polarity.

## Course bible

Each chart uses the authored control points and the same Catmull–Rom subdivision spacing as the cooker. Gate positions are drawn to the nearest plotted sample. Use the cooked timing CSV for full precision. The editable source is the respective course file and [section notes](COURSES.tsv).

| New route | Editable | Plan, surface and elevation |
|---|---|---|
| Windward Steps | [Course](../assets/tracks/13-windward.course) | [Chart](diagrams/course-windward.svg) |
| Tideworks Oval | [Course](../assets/tracks/14-tideworks.course) | [Chart](diagrams/course-tideworks.svg) |
| Ochre Bench | [Course](../assets/tracks/15-ochre.course) | [Chart](diagrams/course-ochre.svg) |
| Dry Fork Return | [Course](../assets/tracks/16-dryfork.course) | [Chart](diagrams/course-dryfork.svg) |
| Alder Traverse | [Course](../assets/tracks/17-alder.course) | [Chart](diagrams/course-alder.svg) |
| Hoarfrost Bowl | [Course](../assets/tracks/18-hoarfrost.course) | [Chart](diagrams/course-hoarfrost.svg) |
| Gantry Proving Ground | [Course](../assets/tracks/19-gantry.course) | [Chart](diagrams/course-gantry.svg) |
| Ballast Exchange | [Course](../assets/tracks/20-ballast.course) | [Chart](diagrams/course-ballast.svg) |
| Glacier Shelf | [Course](../assets/tracks/21-glacier.course) | [Chart](diagrams/course-glacier.svg) |
| Basalt Runoff | [Course](../assets/tracks/22-basaltrun.course) | [Chart](diagrams/course-basaltrun.svg) |
| Flint Switchback | [Course](../assets/tracks/23-switchback.course) | [Chart](diagrams/course-switchback.svg) |
| Ember Caldera | [Course](../assets/tracks/24-caldera.course) | [Chart](diagrams/course-caldera.svg) |

## Vehicle bible

All values are synthetic. The [catalog](../src/vehicles.cpp) specifies geometry, mass distribution, drive and locking, springs, dampers, travel, peak torque, rev limit, gearing, brakes, aero and fuel for each car. The [driveline](../src/driveline.cpp) derives each engine curve from its torque and rev limits. New cars unlock after 5, 13, 19 and 25 medals respectively.

| Car | Drive and intent | Mass | Spring | Travel |
|---|---|---:|---:|---:|
| Mica S2 | Front drive road starter | 960 kg | 26.0 kN/m | 0.19 m |
| Lumen R | Rear drive with limited slip | 1080 kg | 34.4 kN/m | 0.16 m |
| Garnet 4 | All-wheel drive with rough-road travel | 1350 kg | 35.3 kN/m | 0.23 m |
| Tarn GT | Rear drive high-downforce tarmac car | 1490 kg | 48.0 kN/m | 0.15 m |
| Fallow 160 | Front drive gravel car with a short final drive | 1145 kg | 29.3 kN/m | 0.24 m |
| Scoria X | Locked all-wheel drive and long travel | 1530 kg | 32.5 kN/m | 0.28 m |
| Ibis 12 | Rear drive with an open differential | 1240 kg | 31.1 kN/m | 0.22 m |
| Vektor V | High torque all-wheel drive and stiff springs | 1600 kg | 50.2 kN/m | 0.16 m |
| Kelp Cup | Light front drive braking and weight-transfer exercise | 875 kg | 28.8 kN/m | 0.17 m |
| Rowan RS | Locked all-wheel drive, shorter gearing and gravel setup | 1250 kg | 30.2 kN/m | 0.28 m |
| Ferric S | Low rear-drive coupe with stiff springs and rear-biased mass | 1325 kg | 49.6 kN/m | 0.15 m |
| Vesper E | All-wheel drive endurance with a larger tank and wet preset | 1435 kg | 37.5 kN/m | 0.22 m |

The 160–240 kPa tune is a bounded dimensionless approximation around 200 kPa. Pressure influences relaxation length, friction and heat generation. Compound, local material, wetness, heat and wear multiply the tire capacity. Weather moves linearly between its start and end wetness from 10 to 50 seconds after the race clock starts. Snow uses its own synthetic friction curve. The entire force path is in [vehicle dynamics](../src/vehicle.cpp), [track sampling](../src/track.cpp) and [the tire law](../src/tire.cpp).

## Four walkthroughs

1. Follow Oxide braking from the [split-grip route](../assets/tracks/07-oxide.course) to the [wheel forces](../src/vehicle.cpp). Run `make career-demo` for a fixed-input brake-bias comparison at two planner speeds. A fixed open-loop trace can leave one car off line or unfinished. This measures causal response to setup, while skilled adaptation requires a new driver study.
2. In Hoarfrost, follow [the snow surface](../assets/tracks/18-hoarfrost.course) into the [grip lookup](../src/track.cpp) and change the pressure on the Rowan RS. The demo reports the same input prefix, energy change and terminal status for both pressures. A separate full-lap table extends the steady-speed run with a fixed final control until each car clears the finish. The extension lasts at most 300 ticks.
3. In Flint Heat Cup, qualify once, finish a heat and quit on the results screen. Reload the profile and select the entered car to continue at the next heat. The [career state](../src/storage.cpp) persists per-entrant points and elapsed time until final classification.
4. Retry a failed Windward license. The [second witness](../src/career_tool.cpp) deliberately recovers until DNF, saves, repairs and refuels using garage rules, reloads and finishes without skipping the round. If a profile cannot be read, preserve the original and start a separate recovery profile.

## Migration and dependencies

The profile schema is written atomically as V5. V1–V4 saves retain the first two preview events in each tier by original identity. New slots start empty. Advancement resumes at the first missing event. Earned medals, credits, records, keymap, wheel polarity, car condition and compatible garage settings carry over. A failed save read leaves the original untouched. Replays V1 and V2 use the original eight-car opponent roster and neutral pressure. V3 stores starts, weather and championship roster use. Replays are checked against live simulation before ghost playback.

Runtime assets are original authored geometry, procedural presentation and synthetic motor audio. Raylib 6.2 provides the window, drawing, audio and input. The platform bundle is statically linked and includes cached upstream [Raylib](licenses/raylib.txt) and [GLFW](licenses/glfw.txt) license notices. Python 3.12+, Make, Apple Clang or Clang and Graphviz support development, verification and diagrams. The preview simulation uses binary64 state at 120 Hz with two SI substeps and floating-point contraction disabled.
