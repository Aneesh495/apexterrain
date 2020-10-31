# Engineering studies

## Chassis and suspension

Let `u` be suspension compression, `n` the contact normal, and `v_p = v + omega × r` the velocity at a contact patch. A unilateral normal load uses the clamped sum of the spring, a progressive bump contribution, rebound or bump damping, and axle anti-roll load. The load and the tangential tire force contribute `F` and `r × F` to the centre-of-mass equations. In body coordinates the angular equation is `I omega_dot = tau - omega × (I omega)`. Rotation advances through a normalized quaternion increment. A small angular damping term is a reduced-order aggregate loss.

The analytical vertical equilibrium is `sum(Fz) = mg`. Pitch balance puts the front fraction at the configured centre-of-mass lever-arm ratio. Increasing deceleration loads the front by approximately `m |a_x| h / L`. The fixture compares the dynamic trace with that quasi-static estimate after applying the brakes. A ballistic test checks `y(t) = y0 - g t²/2` and checks the error decreases from one to eight substeps. The model uses an effective sprung contact. Unsprung components have rotational inertia and no separately integrated vertical mass.

## Slip, force and tire selection

Signed longitudinal slip is `(r omega - v_long) / max(2.2, |v_long|, .75 |r omega|)`. The lateral angle is evaluated using absolute longitudinal speed so side-force direction remains coherent in reverse. An exponential relaxation state filters the demand. A scalar compliance correction softens the longitudinal response before wheel reaction, and the applied torque cannot reverse the predicted rim/contact speed mismatch in one step.

Both nonlinear response curves are constrained by the same load-sensitive circular envelope. Brush demand uses a cubic approach to saturation. The alternate synthetic variant uses a sinusoid of arctangent to reduce the force at very large slip. Its two constants are fitted to ten authored synthetic normalized-force targets. A six-point synthetic holdout measures interpolation error. This comparison establishes behavior on the design curve. Licensed road or rig measurements are unavailable. The road compound favours dry hard surfaces, gravel favours loose surfaces, and rain retains more hard-surface grip at high wetness. Excess heat and wear reduce effective grip.

## Contact sensitivity

The road proxy separates signed lateral offset, longitudinal grade and camber. A wheel crossing the curb samples a continuous height bump but changes contact material. The split-mu fixture brakes a car whose left and right contacts see different grip. The independent plane test checks the grade normal. The track cook rejects repeated points, abrupt alignment changes, high grades and overlapping separated ribbons. Barrier reaction is calculated independently of the wheel contact forces. The reference tracks model a single height at a position and cannot represent stacked roads.

## Power, input and assists

Engine torque varies across a normalized RPM curve. A lagged engine state approaches driven axle RPM with a launch floor. Shift timing changes clutch engagement. Differential coupling transfers treatment from the faster to the slower wheel while preserving each driven torque sum. Engine braking and wheel brakes reduce energy through separate paths. The counters measure signed engine delivery and nonnegative brake, rolling resistance, drag, tire and impact terms. The signed kinetic-work ledger closes a discrete transient balance. Applied chassis forces and moments are integrated against midpoint velocities. Wheel torque work uses the angular velocity at the midpoint of each successive drive, brake and contact impulse. The ledger also records wheel-speed limiting, angular damping, gyroscopic and attitude transport defects, pair impulses, and kinetic energy removed by recovery. Imperfect continuous-time contact energy, fuel-to-crank efficiency and suspension storage are outside this kinetic balance.

The slip tests apply a held brake at road speed to vehicles with and without ABS. Per-wheel ABS lowers brake torque when measured slip approaches a lock condition. TCS reduces torque under excess driven slip. The optional yaw assist supplies a bounded corrective moment. These settings are replay inputs. The Oxide wet run logs the separate wheel states and compares assisted and unassisted laps.

## AI, course design and racecraft

The planner estimates curvature in a 16 m window, reduces pace using the less grippy half of the road, and propagates braking constraints backwards. Pursuit follows a speed-dependent preview point with yaw-rate feedback. A small curvature-based offset changes the approach line, and nearby opponents can shift that offset or lower the target speed. Opponent speed and location come from the same vehicle model. When a stuck or inverted car cannot recover by reversing, the AI uses the same penalized route rejoin as the player.

Saltglass starts with an open coastal approach before narrowing into a return leg. Rustwell adds a basin descent with loose banked arcs. Larchgate alternates left and right grip under tree cover. Oxide creates an extended split surface on a level site. Cairn uses sustained grades and exposes service timing across multiple laps. Ashfall offers longer straights before the elimination cut. The six point-to-point layouts have independent centre lines and timed endpoints.

## Timing and budgets

Tick traces measure the engine with graphics and audio outside the sampled section. Frame traces measure native presentation and preserve worst spikes. Short captures accelerate simulation after the braking screenshot. The full profile also records a complete native wet race at real-time speed. Frame summaries use real-time samples. The soak target is fixed-tick simulated time across multiple authentic sessions. It measures repetition, finite state and bounded workload; it does not measure GPU uptime or sustained wall-clock play.

[Reproduction](REPRODUCIBILITY.md) · [Build status](BUILD_STATUS.md) · [Raw workload design](EXPERIMENT_PLAN.md)
