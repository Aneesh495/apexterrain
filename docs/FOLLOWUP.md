# Preview 0.1.1 verification

The full-03 campaign used source `aadb4f17ee7580b990506ef037f967fcf436e34d` on the Apple M2 MacBook Air. All 65 automated checks passed. It repeated the 12-round scripted campaign, 200 paired trials, 300 AI races and 864,000 simulation ticks. All 200 paired trials finished in both arms. The race table retains 2 DNFs and 15 eliminations.

| Follow-up check | Result | Raw evidence |
|---|---:|---|
| Worst independently reconstructed work-energy difference | 0.000137 J, below the 0.002 J bound | Vehicle profiles, campaign and both Oxide arms |
| Flat landing error at eight substeps | 0.60 mm in height and 0.00027 m/s in vertical speed | `physics.log` |
| Barrier encounter at 52 m/s | 2.93 mm in position and 0.092 m/s in lateral speed | `physics.log` |
| Native Oxide race at real-time speed | 62.527 simulated seconds, 3,671 live frames, 17.25 ms p99 and 76.56 ms max | `gpu/real-time/frames.csv` and verified replay |
| Verifier negative controls | Eight expected rejections, including injected drive work | `NEGATIVE_CONTROLS.json` |

Input tests cover default gamepad mode, configured wheel axes, inversion, missing and nonfinite values, and settings persistence. The original wet-race replay also verified unchanged. No connected hardware wheel or controller was tested. The landing, wall, and work checks apply to the implemented reduced-order model. Independent physical calibration and a complete human campaign remain open.

```sh
make verify EVIDENCE=evidence/full-03 EXPECTED=v0.1.1-preview
make verify EVIDENCE=evidence/full-02 EXPECTED=v0.1.0-preview
```

[Release and evidence archive](https://github.com/Aneesh495/apex-terrain/releases/tag/v0.1.1-preview) · [Hosted CI for the executable revision](https://github.com/Aneesh495/apex-terrain/actions/runs/46698035200)
