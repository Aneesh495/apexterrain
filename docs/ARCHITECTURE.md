# Architecture

A build contains a platform-free simulation, a native renderer and control layer, and a separate evidence verifier.

| Component | Ownership |
|---|---|
| [Geometry](../src/track.cpp) | Versioned course parsing, metric samples, static cell index, banked height proxy, grip and directed timing gates |
| [Vehicle](../src/vehicle.cpp) | Chassis and four independent suspension contacts, wheel and engine evolution, energy counters and impact response |
| [Tires](../src/tire.cpp) and [driveline](../src/driveline.cpp) | Force law and split torque, independent of the race state |
| [Race](../src/race.cpp) and [planner](../src/ai.cpp) | Timing, service boxes, status, recovery, opponents, lookahead speed profile and avoidance |
| [Storage](../src/storage.cpp) | Bounded artifact readers, saved career and tune, control quantization, replay and telemetry |
| [Game](../src/game.cpp), [scene](../src/presentation.cpp), [menus](../src/menus.cpp) | Native input, fixed accumulator, camera and graphics interpolation, GUI state, rendering and user feedback |
| [Orchestration](../tools/run_evidence.py) and [verification](../tools/verify.py) | Clean source references, workload execution, raw artifacts, independent checks and replay invocation |

The host calls the core on the main thread. The native window owns the rendering context. The audio callback reads independent atomic scalar snapshots for RPM, gas, surface noise and volume. It does not read a moving `Race`. Track data and cooked samples stay immutable during each session. The workshop edits a draft and promotes it into the preview only after the same constructor used by the game accepts it.

## Walkthroughs

### From steering input to recorded load

[The window](../src/game.cpp) smooths keyboard steering or reads configured analog axes. [Replay storage](../src/storage.cpp) quantizes controls before simulation. [Race](../src/race.cpp) plans the other drivers, evaluates pit state and advances each running car. [Vehicle integration](../src/vehicle.cpp) gathers four contacts, resolves both axles, computes chassis wrench, then updates pose. The HUD consumes interpolated poses and wheel readings. The CSV writer samples every sixth tick and writes the terminal tick separately.

### From edited course to the timing line

[The workshop](../src/menus.cpp) clones the course, changes the selected control point, and reconstructs the [track](../src/track.cpp). Cooking checks metre bounds, slopes and ribbon intersections before generating six timing planes and the cell index. The workshop previews the same road surface used during a race, then exports the editable course and its road mesh. The [course cooker](../src/tool.cpp) additionally exports sector coordinates and material ranges.

### From wet event to evidence

[Campaign rules](../src/campaign.cpp) select wetness and grid. [The integrated harness](../src/tool.cpp) drives Oxide with a rain compound and a changed brake bias, spring rate and final drive. It applies the same brake probe in both assist arms. Input bytes and CSV wheel samples are retained. [The verifier](../tools/verify.py) recomputes the friction bound, checks route progress and uses a separate invocation of the engine to replay the exact input. It rejects a claimed time or sector count that differs from physical evolution.

### From a missed checkpoint to recovery

[The race](../src/race.cpp) tracks the furthest continuously cleared route distance. Drive direction, ribbon position and the expected plane all matter. Stepping outside the corridor creates a penalty after the grace interval. A recovery request returns to a pose just behind the last cleared position, preserves fuel, wear and previous penalties, adds five seconds, and pays no timing credit. The determinant is the next real swept crossing. A seventh request terminates as a DNF.

### From career result to resumed profile

[Career posting](../src/storage.cpp) verifies round, course, rule and car access before awarding points. The [game](../src/game.cpp) writes the result through a temporary file and same-volume rename. Reloading an old profile keeps credits and medals, fills fields introduced by the current versions, and rejects trailing junk. The next career race starts with the already saved fuel and damage. Repairs and refuelling affect only the selected car.

[Editable diagrams](DIAGRAMS.md) · [Decisions](DECISIONS.md)

## Expanded championship

The [event catalog](../src/campaign.cpp) binds course identities, timed formats, starts and weather. The [profile state](../src/storage.cpp) authorizes entry, persists partial heat standings, migrates preview medals and posts earned credits. The native game and the acceptance runner call those entry points and submit recorded controls through the same race step. Render assets and AI consume those same course and vehicle models. The independent [career verifier](../tools/career_verify.py) rebuilds and replays trusted inputs, intersects gate planes and rederives campaign progression from classified entrants. See the [championship diagram](diagrams/championship.svg).
