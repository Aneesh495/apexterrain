# Simulation and race contracts

## Units and frames

Use metres, seconds, kilograms, newtons, joules, litres, radians and radians per second. X points right, Y up, Z forward at identity. Positive yaw rotates forward toward right. Chassis orientation maps body axes into world. Linear and angular velocities are world vectors. Wheel order is front left, front right, rear left, rear right. Engine RPM is explicit and is converted to rad/s for work. Position correction and service are race operations and never feed a propulsion force into the tick.

The fixed step is 1/120 second. Each call uses two substeps of 1/240 second by default. Vehicle updates take double precision and ordered container iterations. Presentation interpolates between the two most recent complete states. An OS frame stall beyond the input clamp can lose real-time pacing on the local client. The race clock counts simulated ticks and preserves the periods spent in recovery and service.

## Course grammar

A version-1 file starts with `APEX_COURSE 1 id "Display name" environment topology roughness wetness`. Each following record is `node x y z half_width bank material_left material_right`. IDs use lower-case ASCII, digits and hyphens. Topologies are `open` and `closed`. Surface tokens are `asphalt`, `gravel`, `dirt`, `grass`, and `curb`. Courses are limited to 64 KiB, 4 to 96 nodes, 240 to 5,000 m, and one continuous ribbon. Control-point widths are half-widths in metres and bank is in radians. Recovery traps extend from the ribbon through curb, gravel and grass to a penalty wall.

The cooker produces metric OBJ geometry with left and right road halves, normalized course files, a catalog CSV and a six-sector CSV per course. Rendering scenery is generated from course identity and palette on load. Game collisions use the ribbon height proxy. Decorative meshes are presentation-only.

## Race lifecycle

| Format | Start | Terminal rule |
|---|---|---|
| Practice | One car, optional recovery | Leave or restart. Closed course records up to 12 training laps |
| Qualifying | One car, own timed run | Ordered stage or lap sets grid slot against the event target |
| Sprint | Shared grid on open course | First eligible traversal of all sectors with assessed time |
| Circuit | Shared grid on closed course | All scheduled laps and ordered sectors |
| Time Trial | One car and optional replay ghost | Clean or penalized timed traversal, with records reserved for clean runs |
| Rally Stage | Six-second stagger with stage clocks | Finish adjusted by route and recovery penalties |
| Mixed Surface | Shared grid, event wetness and surface materials | Ordered lap or stage on event conditions |
| Endurance | Shared grid over two championship laps | Mandatory three-second service in the assigned box before finish |
| Elimination | Shared grid and scheduled intervals | Last active driver is removed at each cut. Last survivor wins |

A crossing is forward-only. It has a swept fraction and must take place within the gate width and vertical bound. The continuously cleared route must agree with the gate. The chronometer includes penalties. The standings keep DQs, DNFs and eliminations as distinct outcomes. Rivals are processed in a stable order. Wakes slightly change aero forces inside a defined geometric range.

## Artifacts

Profile versions 1 through 3 reconcile to version 4. Profiles have a bounded record list, per-car setup, condition, unlocks, and wheel axis polarity. Replays serialize session identity, weather, starting condition and four bounded integer input fields per tick. The player control stream, opponents and physics share runtime behavior. A replay includes the terminal state hash, seconds, ordered gate count and outcome. The parser rejects malformed, oversized or out-of-range files.

Telemetry rows identify ticks, course, car, event, weather, chassis state, controls, race progress and four tire blocks. The CSV reports N, rad/s, °C, slip unit fractions and energy counters in J. The work ledger includes signed contributions to kinetic energy from chassis forces and moments, driveline and wheel impulses, collision, and recovery. The export records body angular rate so a second implementation can recompute kinetic energy. The project keeps raw inputs and counters alongside summaries so plots can be reconstructed.

[Experiment plan](EXPERIMENT_PLAN.md) · [Reproduction](REPRODUCIBILITY.md)
