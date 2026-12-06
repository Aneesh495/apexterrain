# Architecture decisions

## 01. A standalone C++ core

A single game-owned runtime would allow direct draw calls from vehicle code. The platform-free core gives tests, scripted sessions and the native game one rules implementation. The cost is an explicit presentation boundary and extra build targets.

## 02. Fixed binary64 clock

Frame-coupled integration would be easier to wire up but would change the tire and timing response on a slow display. A fixed 120 Hz clock and default two substeps give stable timing and allow the exact replay verifier on one target. The renderer interpolates snapshots. Extra substeps increase contact cost.

## 03. Quaternion attitude with body inertia

Euler angles would simplify debugging but make recovery through unusual attitudes awkward. A quaternion maps body directions to world and a diagonal principal-axis tensor supports gyro terms. Inertia values are synthetic and computed from dimensions.

## 04. Bounded unilateral contact

A multibody solver with explicit unsprung masses would model high-frequency wheel hop. The preview uses four independent vertical contact queries and per-axle roll coupling. There is less state and a tractable force ledger. It cannot support that wheel-hop claim.

## 05. Road ribbon and static cells

A general triangle collision mesh would support bridges, but requires a more complex road inference and normal strategy. Authored ribbons give race timing and visible geometry one metric representation. Cell lookup has a bounded exact scan fallback near terrain outside the road.

## 06. Two tire response laws

Independent per-axis traction caps would permit impossible combined forces. Both tire laws normalize demand through one circular envelope, so brake and turn use a shared capacity. The response families are synthetic and deliberately use the same load correction and thermal state.

## 07. Spindle dynamics and torque allocation

Applying a drive force directly to the chassis would bypass rotating inertia and obscure locking and wheelspin. Torque allocation feeds the rim first and tire impulse acts back on the wheel. Very low speed remains a regularized regime.

## 08. Ordered swept timing and route continuity

Using only a finish crossing would accept shortcut laps. A direction, plane width, route clearance and six expected gates are checked together. The code intentionally holds penalties and resets in the race state, outside the mechanical model.

## 09. Deterministic planner

A learned controller would need training and held-out evaluation. The built-in controller uses curvature, friction, geometric pursuit and observed traffic. Its baseline uses the same steering and physics with a fixed speed target to isolate the value of the pace plan.

## 10. Quantize before live execution

Quantizing only during export would make replay inputs differ from the live run. The game executes the quantized stream and stores those exact values. Playback needs the same engine and assets. Saved results cannot stand in for replay.

## 11. Versioned atomic local saves

Saving directly over the career file could lose a previous valid profile. The writer creates a sibling and renames on success. Readers validate a bounded schema and reconcile prior versions. A single process is the intended writer. Cloud sync and concurrent last-writer arbitration remain outside the preview.

## 12. Capture variance through raw observations

A single average hides CPU spikes and frame stalls. Evaluation retains samples, source identity, workload counts, validated replay and failures. Separating orchestration and verification reduces reliance on pass booleans and lets deliberate corruptions exercise semantics.

## 13. Preserve campaign identity through migration

The expanded schedule interleaves preview rounds with new layouts and conditions. Migrate by the original identity mapping, keep earned medals and place the first new requirement at the first open slot. Keep the older course and vehicle indices stable for replay.

## 14. Persist classification between heats

Heat results survive restart. Record points and elapsed times by starting entrant identity, retain the qualified car through the series and update the award after all heats classify. Each driver advances through the same race step.

## 15. Conditioned inputs enter the replay header

Weather, launch mode and tune pressure affect a physics run. Store those input values in the V3 replay header, leaving V1 and V2 input defaults intact. Recheck inputs against trusted event rules before interpreting the finish as career evidence.
