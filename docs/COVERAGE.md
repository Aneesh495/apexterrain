# Preview coverage

| Gate | Status | Evidence or remaining work |
|---|---|---|
| G01 Integration | Passed | Binary64 fixed step, analytical force equilibrium and ballistic substep sweep in `physics.log` |
| G02 Suspension | Passed | Curb travel, dynamic pitch and roll, split contact and anti-roll fixtures |
| G03 Tires | Passed on synthetic targets | Combined slip envelope, reverse and low-speed signs, wet mixed-surface traces and frozen synthetic fit |
| G04 Powertrain | Unverified in full | Positive engine work, dissipative brakes and analytic first-tick aero loss pass. A closed transient energy residual is open |
| G05 Contact | Unverified in full | Curb, split grip, airborne, reverse and pairwise collision tests pass. Independent high-speed contact comparison is open |
| G06 Timing | Passed | Track cook, directed plane test, clean time trials on each layout and corrupted gate rejection |
| G07 Courses | Passed | Twelve distinct course sources, exported ribbons and sector CSVs across six environments |
| G08 Vehicles | Passed | Eight finished telemetry profiles, distinct mechanical configuration and exact replay |
| G09 AI | Passed | Two hundred paired trials and three hundred races. DNFs remain in the public outcome counts |
| G10 Race formats | Passed for scripted campaign | Shared and staggered starts, pit service, elimination, scoring, progression and clean records exercised |
| G11 Complete manual campaign | Unverified | Fresh-save scripted campaign and reloads passed. A full human completion is open |
| G12 Physical inputs | Unverified | Native capture verifies menus, camera, audio path and live HUD. Physical gamepad and wheel verification is open |
| G13 GPU and soak | Measured | Native window captures and frame times at two viewport sizes, 12-entrant tick traces and 864,000 simulated soak ticks. A wall-clock hours-long native soak is open |
| G14 Replay | Passed | Exact controls, outcome and same-target state hash in deterministic terminal replays |
| G15 Playtest and numerical studies | Unverified in full | Renderer and layout defects reproduced and corrected. Independent human playtest series and permissioned traces are open |
| G16 Verifier | Passed | Invalid traction, fabricated time, missing gate, altered inputs, incorrect source, missing data and corruption rejected |

The repository is a preview. Synthetic targets exercise the physics with known inputs. External or road-calibrated results require compatible licensed measurements or an independent implementation with the same model assumptions.
