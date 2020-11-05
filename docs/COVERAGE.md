# Preview coverage

| Gate | Status | Evidence or remaining work |
|---|---|---|
| G01 Integration | Passed | Binary64 fixed step, analytical force equilibrium and ballistic substep sweep in `physics.log` |
| G02 Suspension | Passed | Curb travel, dynamic pitch and roll, split contact and anti-roll fixtures |
| G03 Tires | Passed on synthetic targets | Combined slip envelope, reverse and low-speed signs, wet mixed-surface traces and frozen synthetic fit |
| G04 Powertrain | Passed for discrete model | Independent kinetic energy and signed work reconciled at every sampled tick. Fuel-to-crank calibration remains open |
| G05 Contact | Passed for analytical references | Closed-form landing and 52 m/s barrier fixtures passed. Curb, split grip, airborne, reverse and pairwise collision tests also pass |
| G06 Timing | Passed | Track cook, directed plane test, clean time trials on each layout and corrupted gate rejection |
| G07 Courses | Passed | Twelve distinct course sources, exported ribbons and sector CSVs across six environments |
| G08 Vehicles | Passed | Eight finished telemetry profiles, distinct mechanical configuration and exact replay |
| G09 AI | Passed | Two hundred paired trials and three hundred races. DNFs remain in the public outcome counts |
| G10 Race formats | Passed for scripted campaign | Shared and staggered starts, pit service, elimination, scoring, progression and clean records exercised |
| G11 Complete manual campaign | Unverified | Fresh-save scripted campaign and reloads passed. A full human completion is open |
| G12 Physical inputs | Unverified | Keyboard paths and software axis mapping are tested. Physical gamepad and wheel verification is open |
| G13 GPU and soak | Passed for registered workload | A complete real-time native wet race passed its frame budget. Two viewport captures, 12-entrant tick traces and 864,000 simulated soak ticks were retained |
| G14 Replay | Passed | Exact controls, outcome and same-target state hash in deterministic terminal replays |
| G15 Playtest and numerical studies | Unverified in full | Renderer and layout defects reproduced and corrected. Independent human playtest series and permissioned traces are open |
| G16 Verifier | Passed | Invalid traction, fabricated time, missing gate, altered inputs, unaccounted work, incorrect source, missing data and corruption rejected |

The repository is a preview. Synthetic targets exercise the physics with known inputs. External or road-calibrated results require compatible licensed measurements or an independent implementation with the same model assumptions.
