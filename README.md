# Apex Terrain

A C++23 vehicle dynamics engine and the original 3D racing game **Gravel Circuit**. Qualify and race across six championship tiers with 36 events, 24 courses and 12 cars. Tune tire pressure and brake balance, race same-physics opponents, manage pit service and chase local time-trial ghosts.

![Gravel Circuit on Saltglass Loop](docs/media/gravel-circuit.png)

## Play

Download the Apple Silicon build, unzip, and open **Gravel Circuit.app**. The app uses ad hoc signing and targets macOS 26 or later. [GitHub Releases](https://github.com/Aneesh495/apexterrain/releases)

Build from source with Clang, Make, pkg-config and Raylib 6.2.

```sh
make doctor
make build
make race
```

Use WASD or the arrow keys to drive. Space brakes, R reverses, C recovers, E services, V changes camera, T opens tire telemetry and Esc pauses. Start at **Driving Guide** or qualify for the first **Campaign** event.

## Verify

```sh
make test
make course-check
make career-demo
make acceptance RUN_ID=career-01 GPU=--gpu
make career-verify EVIDENCE=evidence/career-01 EXPECTED=HEAD
```

[Championship guide and course bible](docs/CHAMPIONSHIP.md) · [Architecture](docs/ARCHITECTURE.md) · [Diagrams](docs/DIAGRAMS.md) · [Reproduction](docs/REPRODUCIBILITY.md) · [Build status](docs/BUILD_STATUS.md)
