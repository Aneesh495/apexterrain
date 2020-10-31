# Reproduction and recovery

Use Apple Clang 21 with Raylib 6.2, GNU Make and Python 3.12 or later for the reference package. Portable core tests use any C++23 standard library that supports the specified language features. No network access is required to build the source after installing Raylib and the compiler.

```sh
make doctor
make -j4 build
make test
make track-cook
make campaign-smoke
make telemetry
build/apex-tool walkthrough build/wet-comparison
build/apex-tool verify-replay build/wet-comparison/oxide-assisted.replay
```

For captured graphics, use a logged-in desktop. `make playtest` drives the native executable using a deterministic steering planner through the raw player control path. The first seconds are sampled in real time. The replay and wheel CSV are written under the capture directory. To exercise the keyboard, launch `make race` without capture flags.

For source-bound evaluation, use a fresh `RUN_ID`. The renderer needs permission to access the desktop session for a full profile.

```sh
make acceptance PROFILE=diagnostic RUN_ID=local-check
make acceptance PROFILE=full RUN_ID=reference-01
make verify EVIDENCE=evidence/reference-01 EXPECTED=<source-commit-or-tag>
```

The runner reserves 400 MB before starting. The default machine allocation ceiling is 400 GB. A host owner may supply a different threshold through `MACHINE_CAP_BYTES`. The preview runner reports incomplete full acceptance when manual, publication or reference-data evidence remains open. A failed run leaves raw observations and command status under its immutable run ID.

`SOURCE_INPUTS.json` commits the executable and workload source bytes. `DATASETS.json` describes synthetic inputs. `ENVIRONMENT.json` records host, versions and precision. `COMMANDS.jsonl` records invocation and exit. `RESOURCES.json` samples storage. `MANIFEST.json` inventories file hashes. `ACCEPTANCE.json` reports measured criteria and open work. The verifier independently reconstructs the source inventory, physical bounds, workload counts and selected replays. Make builds the requested source revision inside a temporary archive before replaying evidence. Verification accepts a commit or an annotated preview tag.

Use `APEX_STATE` or the native `--state` flag to choose a profile directory. Copy `career.save` before diagnosing corruption. Restore the last coherent file and reopen its session. Completed replays remain usable if a profile is lost. An interrupted save may leave a sibling temporary file that can be inspected. Keep only evidence produced by a matching executable commit when making cross-version comparisons.

```sh
make release
unzip -t dist/gravel-circuit-0.1.1-macos-arm64.zip
```

A release includes an ad hoc signed application and an SHA-256 file. The packaged launcher locates assets relative to its own app bundle.

## References and provenance

The courses, procedural geometry, car definitions and generated audio are authored for this project. System fonts are loaded locally. Synthetic vehicle parameters do not claim manufacturer calibration. The game does not use FIA brands or official competition rules.

Raylib supplies platform graphics and audio, and its GLFW backend supplies window and input integration. See the distributed dependency notices. [Raylib notice](licenses/raylib.txt) · [GLFW notice](licenses/glfw.txt)

Project Chrono describes distinct levels of fidelity for rigid, semi-empirical and flexible tires. The reference is taxonomic. No Chrono reproduction result is claimed. The FIA sporting rules informed the separation of qualification and event classifications. [Chrono vehicle module](https://api.projectchrono.org/group__vehicle.html) · [Chrono tire model manual](https://api.projectchrono.org/5.0.0/wheeled_tire.html) · [FIA rallycross sporting rules](https://www.fia.com/system/files/documents/2026_rallycross_sporting_regulations_-_clean.pdf)

## Share a local ghost

Copy a solo time-trial replay from your profile's `ghosts` directory. The other player can verify and install the file with the same preview revision. Imported ghosts are scoped to course, car and weather. An equal or quicker local record remains in place.

```sh
build/apex-tool import-ghost shared.replay "build/local-state"
```


## Wheel mapping

Use Settings → Wheel mode for a controller that the platform exposes through the gamepad API. Standard gamepad mode uses the default axis layout. In wheel mode, each axis button cycles indices 0 through 7 and then repeats them inverted. Missing axes supply no analog input, and the configured steering dead zone applies in either mode. Mechanical feedback and standalone USB device support depend on the platform.
