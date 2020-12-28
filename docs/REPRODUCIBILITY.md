# Reproduction and recovery

Build and test with C++23, Python 3.12+, Make, pkg-config and Raylib 6.2. Graphviz renders the architecture diagrams. Use a fresh output path for each career witness and evidence run.

```sh
make doctor
make -j4 build test
make track-cook docs
make campaign-smoke
make career-audit course-check career-demo CAREER_EVIDENCE=build/check
make career-playthrough CAREER_EVIDENCE=build/check WITNESS=0
make career-playthrough CAREER_EVIDENCE=build/check WITNESS=1
make acceptance RUN_ID=career-01 GPU=--gpu
make career-verify EVIDENCE=evidence/career-01 EXPECTED=HEAD
```

The acceptance runner builds an isolated Git archive, so commit your changes before use. Leave off `GPU=--gpu` for headless verification. The runner caps concurrent jobs, retains command exits and timeouts and checks both local component storage and volume headroom. Standalone verification rebuilds the engine at the requested trusted source and recomputes the important values from replay inputs.

If a race or proof stops, inspect `COMMANDS.jsonl`, the failing command log and the partial tables. Preserve the original run and use a fresh run ID after addressing the problem. Save errors surface in the app footer. A broken primary save stays in place and the app uses a separate recovery file. If both are invalid, move a verified backup into place before saving.

To repeat the frozen 12-round workload and use the old verifier, use a separate checkout at the preview reference with portable build paths.

```sh
git clone https://github.com/Aneesh495/apexterrain.git apexterrain-preview-check
cd apexterrain-preview-check
git checkout 3bc6a972c6badabf62eb5a0ff8fb90491e7f0421
make acceptance PROFILE=full RUN_ID=full-04-preview-regression MACHINE_CAP_BYTES=400000000000
```

That runner may return incomplete acceptance after verifying the executed workloads. Check its `ACCEPTANCE.json` for the difference. The frozen verifier retains its original expectations and source identity. The current `make verify EVIDENCE=… EXPECTED=…` can also check an existing old bundle against its trusted revision.
