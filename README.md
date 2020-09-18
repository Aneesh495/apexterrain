# Apex Terrain

A C++23 vehicle dynamics engine and the original 3D racing game **Gravel Circuit**. Work through twelve championship rounds across coast, canyon, forest, industrial, alpine and volcanic tracks. Tune eight cars, race same-physics opponents, and inspect the tire loads behind a wet braking run.

## Play the preview

Download the Apple Silicon macOS build from Releases, unzip, and open **Gravel Circuit.app**. The preview uses ad hoc signing and targets macOS 26 or later.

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

[Build status](docs/BUILD_STATUS.md) · [Experiment plan](docs/EXPERIMENT_PLAN.md)
