# Apex Terrain

A C++23 vehicle dynamics engine and the original 3D racing game **Gravel Circuit**. Work through twelve championship rounds across coast, canyon, forest, industrial, alpine and volcanic tracks. Tune eight cars, race same-physics opponents, and inspect the tire loads behind a wet braking run.

![Gravel Circuit on Saltglass Loop](docs/media/gravel-circuit.png)

## Play the preview

Download the Apple Silicon macOS build, unzip, and open **Gravel Circuit.app**. The preview uses ad hoc signing and targets macOS 26 or later. [Preview release](https://github.com/Aneesh495/apex-terrain/releases/tag/v0.1.0-preview)

Build the game from source with Clang, GNU Make, pkg-config and Raylib 6.2.

```sh
make doctor
make build
make race
```

Use WASD or the arrow keys to drive. Space brakes, R reverses, C recovers, E services, V changes camera, T opens tire telemetry, and Escape pauses. Select **Driving Guide** for the first practice session or **Campaign** for the championship. In Time Trial, a verified local best run appears as a ghost.

Raylib owns the platform layer. The standalone engine owns substepped chassis, tire, drivetrain, terrain, timing, rules and AI. The headless tools advance the same simulation as the game.

```sh
make test
make track-cook
make campaign-smoke
make telemetry
make playtest
```

[Measured results](docs/FINDINGS.md) · [Architecture](docs/ARCHITECTURE.md) · [Diagrams](docs/DIAGRAMS.md) · [Reproduction](docs/REPRODUCIBILITY.md) · [Build status](docs/BUILD_STATUS.md)
