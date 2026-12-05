# SpriteGenerator

Procedural pixel-art sprite generator based on cellular automata.

The original is a Godot 3 project (`project.godot`, `Generator/`, `GUI/`). This
repository also contains a C++20 port in `cpp/`, built with CMake, which
produces sprites in batch from the command line on many cores.

## C++ port

### Build

```sh
cmake -S . -B build                 # Release, -march=native by default
cmake --build build -j
ctest --test-dir build --output-on-failure
```

CMake options:

| option | default | meaning |
| --- | --- | --- |
| `SPRITEGEN_ARCH` | `native` | value for `-march`; `x86-64-v4` gives a portable AVX-512 binary, `x86-64-v3` builds the scalar noise path |
| `SPRITEGEN_USE_ZLIB` | `ON` | compress PNGs with zlib when it is found (otherwise PNGs are stored uncompressed) |
| `SPRITEGEN_BUILD_TESTS` | `ON` | build `spritegen_tests` and `godot_parity` |

### Use

```sh
./build/spritegen -s 1337 -x 8                  # sprites/1337.png, upscaled 8x
./build/spritegen -s 0 -n 10000                 # 10k sprites, seeds 0..9999, all cores
./build/spritegen -n 256 --sheet 16 -x 2        # one 16x16 sprite sheet
./build/spritegen -s 42 -f 8 -x 4               # 8-frame idle animation strip
./build/spritegen --bench -n 100000             # throughput, no files written
./build/spritegen --help
```

Each run writes `manifest.tsv` with every sprite's seed and generated name.
Options cover size (`-W/-H`, default 45x45), palette size (`-c`), `--no-outline`,
upscaling, animation frames/amplitude and thread count (`-j`).

### Fidelity to the Godot version

The port repeats the GDScript pipeline step for step and consumes the random
stream in the same order. A seed therefore gives the same sprite (as exported
by the GUI's Export button) and the same name as the original:

* `random.hpp` re-implements Godot 3's PCG32 global RNG (`seed`, `randi`,
  `rand_range`).
* `noise.cpp` re-implements Godot 3's `OpenSimplexNoise`, including its seeding
  and float/double mix. Built with `-ffp-contract=off` so no FMA changes the
  rounding.
* Original quirks are kept on purpose. For example, `GroupDrawer` fails to
  erase small groups, so they still count when deciding which holes are drawn.
  GDScript's negative array indices are also emulated.

`cpp/tests/godot/reference.gd` dumps reference results from the original
scripts with a headless Godot 3.5. Check against them:

```sh
godot --no-window --path . -s res://cpp/tests/godot/reference.gd -- sprites cpp/tests/godot/reference_sprites.txt
godot --no-window --path . -s res://cpp/tests/godot/reference.gd -- noise   cpp/tests/godot/reference_noise.txt
cmake -S . -B build && ctest --test-dir build   # now also runs godot_sprites / godot_noise
```

### Performance notes

* **Threads**: sprites are independent. Each worker thread owns a
  `SpriteGenerator` (all scratch memory is reused) and pulls seeds from an
  atomic counter.
* **AVX-512 noise**: the OpenSimplex kernel computes 8 points per call. It uses
  masked blends instead of branches, and `vpermi2b` lookups (AVX512-VBMI) or
  gathers for the permutation table. Results are bit-identical to the scalar
  kernel (tested).
* **Fewer noise calls**: the original makes 7 fractal-noise calls per cell. The
  port samples each lattice point once into a field, and computes `pow` and the
  palette-contrast test once per mirrored column.
* **Branch-free hot loops**: the cellular automaton is a flat byte loop over a
  zero-padded grid, auto-vectorized to 64 cells per instruction. The flood fill
  and shading use conditional writes and selects in place of unpredictable
  branches.
* **Neighbor test**: `group_is_touching_group` was an O(n·m) pairwise scan.
  The port replaces it with a neighbor bitmap.
