# Experiment plan v1

The reference host is an Apple M2 MacBook Air, arm64, eight CPU cores, ten GPU cores and 16 GB RAM. The engine uses binary64, disables contraction, and advances 120 ticks per simulated second with two vehicle substeps per tick. Within one target, compiler and input set, replay verification requires exact state equality. Cross-target investigations should compare elapsed time within one tick, positions within 0.02 m over 30 seconds, and wheel forces within 20 N.

| Workload | Sampling rule | Pass criterion |
|---|---|---|
| Physics fixtures | All declared cases, with substep, tire/load and weather sweeps | Every analytic tolerance and invariant passes |
| Paired AI | 200 paired sessions with seeds 100 through 299, rotating every course, eight cars, and nine rain levels | Planner completes at least 98% of starts. Among paired finishes, median time is at least 5% lower than the fixed controller |
| AI races | 300 sessions with seeds 701 through 1000 across a fixed course/weather grid. Retain finishes, eliminations, DNFs, DQs and resets | All sessions terminate. Every course has a clean standard AI finish. At least 97% of non-elimination entrants finish |
| Campaign | One fresh profile, ordered rounds, canonical result posting and disk reload after each round | All 12 rounds unlock solely from race results |
| Vehicle profiles | Eight cars on Saltglass, one round per car, identical weather and driver | Eight finishes, usable runs and replay equality |
| Walkthrough | Oxide event and rain setup. Identical 0.72 s brake pulse in each arm. Compare enabled ABS/TCS with both disabled | Both finish, valid ordered sectors, replay equality, wheel forces within capacity |
| Tick budget | Ashfall, 12 entrants with rain, seeds and duration fixed by the source workload, 21,240 samples | 99th percentile below 6.25 ms, giving at least 25% of an 8.333 ms tick as headroom |
| Soak | 7,200 aggregate simulated seconds, 864,000 fixed ticks across repeated bounded four-car sessions | Exact target, finite state at every 120-tick probe, no timeouts or silent restarts |
| GPU and input | Native OpenGL, 1280 by 800 and 850 by 530, rain race with terrain, cars and telemetry | Visual capture and actual pacing evidence on the reference host. Report gamepad and wheel unavailable if there is no physical device |

The fixed AI uses a centerline, fixed speed target and the same steering controller, tire models, assists and chassis as the planner. The pair is the independent unit. Exclude neither failures nor penalties from completion counts. Compute the time effect for jointly finished pairs and give the denominator. Race entrants are correlated within a heat. Report both heat and entrant counts.

The diagnostic profile runs 12 paired sessions, 12 races and 120 simulated soak seconds. It has distinct run identities. The full CPU workload allows 25 minutes per long command and a 400 MB evidence allowance. Preserve completed rows from an interruption and retain its actual status. Budget caps are checked before the full run. The project does not claim permissioned vehicle calibration from synthetic or zero-data cases.


## Version 2 amendment

The first full run remains preserved. Version 2 adds an independently authored synthetic tire response table and its bounded grid fit. Ten fit samples and six frozen interpolation probes measure normalized-force RMSE. The target is below 0.015 on the synthetic holdout and lower than the brush response. The fit compares against authored design targets and cannot establish real-tire calibration. UI changes address constrained-space overlap and preserve per-car ghosts. AI and full workload thresholds, splits and stopping rules stay fixed.


## Version 3 work, contact and native timing

All prior workloads keep their seeds, counts and bounds. A new mechanical check independently reconstructs translational, rotational and wheel kinetic energy from telemetry and fixed vehicle inertias. All races start from rest. The signed work terms must account for kinetic energy within 0.002 J at every sampled tick. A separate accumulated absolute integration residual is also limited to 0.002 J. An altered drive-work row must be rejected even with a recomputed manifest.

The flat drop reference uses ballistic motion followed by closed-form, compression-only suspension motion. At 22 ticks and eight substeps the allowed height and speed errors are 1.5 mm and 0.020 m/s. The flat wall reference enters the saturated barrier regime at 52 m/s with the wheels unloaded. The 12-tick endpoint must agree within 12 mm and 0.125 m/s. These are independent calculations for the simplified model. External calibration remains a separate task.

In addition to the two viewport captures, the full profile runs one 1280 by 800 native wet race at real-time speed from green light to the result. It requires at least 3,000 real-time presentation samples and p99 frame time below 20 ms. Record the maximum as well as percentiles. The registered two-hour headless workload still counts simulated time.

## Expanded career protocol

The table above describes the frozen preview workload. For expanded career evidence use the following registered inputs.

| Workload | Design | Decision rule |
|---|---|---|
| Catalog | 24 course trials, 12 vehicle trials and six tiers of six events | Every course and setup yields a six-sector finish. Geometry signatures and mechanical inputs distinguish the catalog records. |
| Career | Two fresh saves with difficulty 0.57 and 0.48, separate car choices and tunes | Each reaches the credits with all 36 event results and the same three extra heat results. Every qualifying and race input is sealed. |
| AI | Race IDs 0–599, seed `7201 + 13 * race ID`, six shards of 100 | Report all terminal outcomes and all contacts. Require at least 90% of non-elimination entrants to finish. Compute 95% bootstrap intervals by whole race for finish and contact rates. Reexecute each shard's first race. |
| Setup | Four courses and vehicles, two controller speeds, two arms, identical initial state and controls up to the first terminal state | Each comparison changes one parameter. Report terminal states, distance, speed, brake and tire work differences. A partial arm counts as a partial observation. The Hoarfrost steady lap also retains a bounded fixed-control extension, enabling a comparison of both complete laps. |
| Native | Extracted codesigned arm64 package at 1280×800 and 850×530 on a supported Mac | Full real-time wet race runs at least 3000 sampled frames with p99 below 20 ms. Extract and replay license and race inputs from native execution. |
| Soak | 864,000 physics ticks across repeated race resets | Retain logs, tick trace, bounds and terminal behavior. |
| Adversarial | Rehashed fake lap, duplicated route, impossible tire temperature, invalid award, different controls, mismatched course, missing replay and corrupted manifest entry | Reject each changed bundle for its recorded reason. |
