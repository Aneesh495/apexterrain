# Reference preview results

[Follow-up full-03 results](FOLLOWUP.md)
Run `full-02` was executed from the verified Git source `ebb714e4a5b10acb84303ea4b5bd51ac76bf0f9f` on an Apple M2 MacBook Air. The independent verifier accepted the executed workloads. The overall brief remains incomplete.

| Claim | Observed value | Raw artifact |
|---|---:|---|
| Core and integration checks | 53 passed, 0 failed | `test.log` |
| Fresh-save campaign | 12 rounds cleared with disk reload after every round | `campaign/campaign.csv` |
| Vehicle telemetry and replay | 8 clean finish and replay pairs | `profiles/` |
| Planner versus fixed pace | 200 joint finishes, 16.19% median time reduction | `paired/paired.csv` |
| Complete AI sessions | 300 terminal races, 1,183/1,185 non-elimination entrants finished | `races/races.csv` |
| AI failure accounting | 2 DNFs in the same Cairn endurance heat, 15 eliminations across knockout heats | `races/races.csv` |
| Headless repetition | 864,000 ticks over two simulated hours | `soak/soak.csv` |
| Twelve-entrant tick sample | p50 0.046 ms, p99 0.154 ms, max 20.378 ms | `bench/ticks.csv` |
| GPU at 1280 by 800 | p99 17.245 ms, max 79.149 ms | `gpu/normal/frames.csv` |
| GPU at 850 by 530 | p99 17.228 ms, max 28.442 ms | `gpu/constrained/frames.csv` |
| Synthetic tire fit | Holdout RMSE 0.00558, brush 0.12903 | `tire-fit.log`, source reference table |
| Verifier negative controls | Seven expected rejections with explicit reasons | `NEGATIVE_CONTROLS.json` |

A timed CPU spike crossed the 8.333 ms tick duration despite p99 headroom. The frame results include a 79 ms normal-size spike. The samples describe this host and fixed workload. The aid comparison is one paired race probe. It does not establish a general lap-time effect.

## Integrated wet walkthrough

The Oxide run used the Garnet 4, rain tires, +0.05 front brake bias, 0.92 spring scale, 1.11 final drive scale and the alternate fitted tire law. The assisted arm finished in 62.527 seconds and recorded 37 ABS-active wheel samples. The unassisted arm finished in 62.653 seconds with zero ABS-active samples. Peak observed wheel loads were 5,416 N and 5,395 N respectively. Both runs passed ordered sector checks and exact replay.

The source archive retains the fresh-save campaign run at Oxide, the matched two-arm braking probe, and two native captures of the matched probe. Inspect the wheel traces while the fitted tire is near its combined-force envelope. Each file retains the data used to compute the result.

![Native Oxide braking trace with active ABS](media/oxide-braking.png)

```sh
build/apex-tool walkthrough build/wet-comparison
build/apex-tool verify-replay build/wet-comparison/oxide-assisted.replay
make verify EVIDENCE=evidence/full-02 EXPECTED=ebb714e4a5b10acb84303ea4b5bd51ac76bf0f9f
```

The first full run predates the separated tire fit and constrained HUD correction. It is retained locally. Version 2 preserves the workload indices and thresholds. The reduced-order solver has no external calibration result or closed global work-energy residual.

[Gate coverage](COVERAGE.md) · [Reference evidence archive](https://github.com/Aneesh495/apex-terrain/releases/tag/v0.1.0-preview)

## Packaged input and graphics checks

The extracted preview app was tested at its 850 by 530 minimum using keyboard-only navigation. Enter opened the championship. Down and Enter started the Club License event. Holding W moved the car and raised RPM. T displayed live wheel loads. Escape froze the race clock and opened pause. Restart reset the countdown, and V selected the bumper camera. The window closed afterward.

The packaged Oxide probe was rerun at 1280 by 800 with reduced visual effects. Its saved replay bytes matched the full-effects capture. The p99 frame times were 17.238 ms with reduced effects and 17.245 ms with full effects. These are single runs and the difference is smaller than run-to-run variation. The matching input and result verify that the switch leaves this race unchanged. [Reduced-effects frame samples](observations/package-reduced-effects-frames.csv)
