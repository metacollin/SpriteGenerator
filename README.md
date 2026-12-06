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
cpp/tests/verify/ab_cli.sh          # byte-for-byte CLI comparison with the original port
python3 cpp/tests/verify/check_outputs.py DIR   # decode GIF/APNG/JSON output with PIL/ffmpeg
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
./build/spritegen -s 42 -f 8 -x 4               # classic 8-frame bob animation strip
./build/spritegen --bench -n 100000             # throughput, no files written
./build/spritegen --help
```

Each run writes `manifest.tsv` with every sprite's seed and generated name.
Options cover size (`-W/-H`, default 45x45), palette size (`-c`), `--no-outline`,
upscaling, animation frames/amplitude and thread count (`-j`).

#### Animation and output formats

```sh
# smooth floating animation, 24 frames, as GIF + APNG + strip/JSON, magnified 4x with MMPX
./build/spritegen -s 42 --anim float --format gif,apng,strip -x 4 --filter mmpx
```

* `--anim none|bob|float`: `bob` is the original Godot animation (each part
  jumps up and down); `float` moves the parts smoothly and keeps holes and eyes
  attached to the body around them. Loops always contain a whole number of
  motion cycles, so they are seamless at any frame count; `-f` sets the
  frames per loop, `--fps` the playback rate, `--cycles` the number of motion
  cycles.
* `--format png,strip,gif,apng`: `png` is the still (or all frames side by
  side), `strip` adds `<seed>.json` in Aseprite's array format (frame
  rectangles, durations, a frame tag and an origin pivot), `gif` and `apng`
  are animated files that loop forever.
* `--filter nearest|epx|scale3x|mmpx` with `-x N` magnifies without blurring:
  [Scale2x/EPX and Scale3x](https://www.scale2x.it/algorithm), and MMPX
  (M. McGuire and M. Gagiu, "MMPX Style-Preserving Pixel-Art Magnification",
  JCGT 2021), which keeps corners sharp while smoothing diagonals. All of them
  only reuse the sprite's own colours.

#### Remaster and the enhanced style

```sh
./build/spritegen -s 7 --preset remaster                    # original colours, selective outline, idle, MMPX 4x (GIF)
./build/spritegen -n 64 --sheet 8 -x 3 --style enhanced     # optional: relit with rounded volumes
```

`--preset remaster` keeps the original colouring and adds coloured outlines,
the idle animation and a smooth 4x magnification.

`--style enhanced` is an optional alternative look; no preset uses it. It
keeps each sprite's shape, names and overall hues and redraws the colours:

* **Lighting:** every part gets a rounded volume from its distance field and is
  lit from the top left (`--light top` for symmetric light). The classic noise
  patterns stay as surface detail. Holes are lit as cavities.
* **Palettes:** perceptual OKLCH ramps whose shadows drift toward blue-violet
  and highlights toward warm yellow, plus a complementary accent colour
  (`--ramp N` shades).
* **Outlines:** coloured instead of black, lighter on the edges that face the
  light (`--outline-style selective|black`).
* **Markings:** a belly patch, spots or stripes in the accent colour
  (`--markings auto|none|belly|spots|stripes`).
* **Dithering:** optional ordered dithering between shades (`--dither`).

#### Eyes and idle animation

```sh
./build/spritegen -s 107 --preset remaster      # idle animation, original eye holes
./build/spritegen -s 107 --style enhanced --eyes auto --anim idle --format gif -x 4 --filter mmpx
```

* **`--eyes auto`** (optional, for automaton creatures): small, compact
  holes high up on a body become real eyes (sclera, iris, pupil, glint), and
  wide holes low on the centre line become mouths. Sprites without such holes
  get eye sockets carved into the head. `--eyes none` removes the original
  darkened eye centres.
* **`--anim idle`:** the main body breathes (squash and stretch about its
  feet), the other parts float, and the eyes blink and glance around. Use
  `--no-blink` or `--no-glance` to turn those off.

#### Body plans

```sh
./build/spritegen -n 32 --sheet 8 -x 2 --body random
./build/spritegen -s 301 --body jelly --preset remaster --anim wiggle
```

`--body blob|jelly|beast|insect|flyer|random` steers the cellular automaton
toward a creature layout: head and torso, legs, arms, horns, a dome with
tentacles, a segmented insect seen from above, or a flyer whose wings grow
from their own automaton. Each plan uses soft shapes that only change the
initial fill probabilities. The automaton still decides the details, and the
same seed keeps its name and palette. A detached head is reconnected, and
specks far from the body are removed. `--anim wiggle` adds a jelly-like
travelling wave, and `--anim auto` picks the motion that suits the body plan.

#### Limbs and gaits

```sh
./build/spritegen -s 301 --body insect --appendages auto --anim walk --preset remaster
./build/spritegen -n 16 --preset creature        # random body plan, limbs, matching motion
```

`--appendages auto` adds rigged chains suited to the body plan:

| body | chains |
| --- | --- |
| beast | legs (two or four), sometimes antennae or horns |
| insect | six legs and two antennae |
| jelly | tentacles |
| flyer | dangling legs, sometimes antennae |
| blob | sometimes antennae |

Chains are attached inside the body and drawn behind it, so the outline hides
the joints. They are rasterized from their pose every frame: tapered
capsules, or pixel-perfect lines when thin. They are coloured like the body:
the original's noise and lit or shaded edges (with `--style enhanced`,
shaded as cylinders).

* **`--anim walk`:** front-view legs plant their feet with two-bone inverse
  kinematics while the body bobs and shifts its weight. Insects walk in an
  alternating tripod gait.
* **`--anim flap`:** wings beat.
* **`--anim hop`:** the creature hops in place and squashes on landing (any
  body; the walk clip uses it for creatures without legs or wings).
* **Other styles:** tentacles wave and antennae sway.

#### HD re-render

```sh
./build/spritegen -s 107 --preset hd                  # 8x, APNG, idle animation
./build/spritegen -s 301 --preset creature --filter hd -x 6 --format apng,strip
```

`--filter hd -x N` redraws the sprite at N times the resolution instead of
magnifying its pixels:

* **Shapes:** each part becomes a smooth signed-distance field (Catmull-Rom
  interpolation of the cell lattice), so silhouettes and outlines are round.
* **Colour:** `--hd-color vote` keeps the original cell colours.
  `--hd-color shade` (the default for the enhanced style) interpolates the
  lighting and requantizes it to the same palette ramps.
* **Eyes and limbs:** eyes are drawn as discs and limbs as capsules.
* **Motion:** poses are applied to every HD pixel, so motion moves in
  1/N-cell steps.
* **Palette:** only the sprite's own colours are used, so GIF output stays
  lossless.
* **Options:** `--aa` gives a semi-transparent anti-aliased edge (APNG),
  `--hd-outline W` sets the outline width, and APNGs are stored indexed when
  they fit in 256 colours.
* **Speed:** with fewer sprites than threads, the frames of each sprite render
  in parallel.

#### Skeleton creatures

```sh
./build/spritegen -n 16 --sheet 8 -x 3 --body humanoid
./build/spritegen -s 5 --body humanoid --view front --clips all --format png,strip,gif -x 3
./build/spritegen -n 64 --sheet 8 -x 2 --body rig            # a mix of all eight kinds
./build/spritegen -n 8 --preset game                          # all game clips, sheet + JSON + GIFs
./build/spritegen -n 32 --sheet 8 -x 3 --body freeform        # grown by the automaton, then rigged
```

`--body humanoid|quadruped|serpent|fish|bird|plant|spider` builds a creature
from a random skeleton instead of the cellular automaton; `--body freeform`
grows one with the automaton and rigs it (below). `--body rig` picks one of the
eight per seed, and `--body any` also mixes in the automaton's body plans. The
seed still gives the name and both palettes of the original sprite.

* **Colouring.** The skin is coloured exactly the way the original colours
  its cells:
  * fractal noise picks the palette entry;
  * top edges are lit and bottom edges shaded;
  * colour boundaries get a highlight.

  Each body part (limb, tail, ear, fin) shifts along the palette or takes
  the second palette, and the seams between parts are lit and shaded like
  the original's separate blobs. The far side of a side view is darker.
  There is no smooth 3D lighting, and skeleton creatures have no eyes.

* **Body.** Bones carry smooth flesh: round cones and ellipses blended into
  one surface. Limbs blend only into the torso, never into each other, so
  arms and legs stay separate.
* **Variety.** Proportions vary within each archetype's variants:
  * humanoids: brute, imp, lanky, chibi, knight, slim to stocky, with tails,
    pointed ears, horns and spikes;
  * quadrupeds: hound, bear, cat, bull, lizard, dragon, with snouts and
    jaws, ears, horns, spikes and tails;
  * serpents: viper, cobra (with a hood), python, sea serpent (with fins),
    with a jaw and a flicking tongue;
  * fish: tuna, puffer, angler (with a lure), piranha (with teeth), with
    tail, dorsal and pectoral fins;
  * birds: songbird, crow, raptor, heron, owl, with a keratin beak, thin legs
    and toes, three-bone wings and a tail fan;
  * spiders: wolf, tarantula, long-legged, with eight three-segment legs
    (pixel lines unless thick), fangs and hourglass markings;
  * plants: flytrap (with snapping jaws and teeth), bulb, tulip, sunflower,
    in a pot or walking on root legs, with leaf pairs on the stalk.
* **Views.**
  * `--view side` (the default) draws the far limbs darker, behind the body.
  * `--view front` mirrors the creature exactly. A quadruped seen from the
    front has its hind legs behind it.
  * `--view top` shows quadrupeds with sprawled legs and a waving body,
    serpents and fish from above, birds in flight, and spiders (their
    default view).
  * Serpents lie on the ground with the head raised in an S. Fish float in
    the middle of the frame. Plants are seen from the front only.
* **Motion.** The clips are real skeletal animation:
  * Feet stay planted with inverse kinematics while the body bobs. The hind
    legs of quadrupeds keep their hocks bent.
  * Humanoids walk and run with swinging arms. Quadrupeds use a lateral walk
    or a trot, and gallop with a flexing spine. Serpents slither with a
    travelling wave and keep their body on the ground. Fish swim with tail
    and fin strokes. Birds hop, or stride with a bobbing head (herons), and
    their run is flight in place with lagging wing joints. Spiders walk in a
    tetrapod gait (four legs at a time).
  * Attacks: a humanoid punches (side) or slams with both arms (front). A
    quadruped bites, rears up, or pounces (top view). A serpent coils and
    strikes. A fish bites, and a puffer inflates. A bird pecks or spreads its
    wings. A spider raises its front legs and strikes with its fangs.
* **Texture.** The colour noise is anchored to the bones, so it moves with
  the body instead of swimming. `--texture organic` (the default) also makes
  the silhouette lumpy; `--texture clean` keeps it smooth.
* **Markings.** A belly patch, spots or stripes in the second palette
  (`--markings`), drawn in the same body-fixed space.
* **HD.** `--filter hd` evaluates the same flesh per output pixel: round
  silhouettes and outlines, sub-pixel motion and anti-aliasing (`--aa`), with
  the colours of the 1x cells. The lit and shaded edges sit on cells that
  move with the creature.
* **Size.** Creatures need at least 20x20 cells; smaller sprites fall back to
  a cellular-automaton creature.

#### Freeform creatures

`--body freeform` has no archetype. The creature is grown the way the original
sprites are, then given a skeleton read off its own shape:

* **Growth.** Soft blobs shape a random fill (a body, sometimes a second lobe,
  shoulders or a head on a neck), and random walks draw the limbs; some walks
  fork. Three steps of the original's automaton rule (a cell lives on with 4
  neighbours and is born with 6) smooth it all into one organic piece. Front and top views are mirrored, like the original; side views grow
  a body with a head in front, legs below and a tail behind.
* **Skeleton.** The thick core becomes a spine on the mirror axis with side
  lobes (front and top views) or a tree of discs (side view). Every limb
  becomes a chain of up to four bones along its ridge, with the flesh radius
  taken from the distance to the shape's edge, and forks branch off their
  limb. A fixed socket bone joins each limb to the body, so the flesh holds
  together however the limb turns.
* **Motion.** Limbs long enough to reach the ground (seen from above: that
  spread sideways) are legs: they walk with inverse kinematics, keep their
  feet planted on the ground line, and alternate (a mirrored pair, or front to
  back). Toes keep their angle and flex on the ground. Creatures with one leg
  or none hop. The other limbs sway as tendrils, and the longest of them
  strikes in the attack. The body only sinks as far as the room under it
  allows, and a pose that would push anything into the ground is corrected.
* **Views.** `--view front|top|side`; by default each seed picks one.

#### Game clips

```sh
./build/spritegen -n 8 --preset game                          # skeleton creatures, all clips
./build/spritegen -n 8 --preset creature --clips all --format png,strip,gif
./build/spritegen -s 77 --clips idle:12@6,attack,hurt --format strip,apng
```

`--clips` renders a set of game animation clips instead of one animation.
`--preset game` gives skeleton creatures with all six clips (sheet,
Aseprite JSON and a GIF per clip); `--preset game-hd` renders them with
`--filter hd -x 4` and adds APNGs.

| clip | default | plays | moves |
| --- | --- | --- | --- |
| idle | 16 frames at 8 fps | loops | breathing, blinks, glances (the `--anim idle` motion) |
| walk | 8 at 10 | loops | walking legs, flapping wings, a jelly wave, or a hop |
| run | 6 at 12 | loops | the walk, faster and larger |
| attack | 6 at 12 | once | wind-up, a fast lunge, recovery |
| hurt | 4 at 10 | once | knocked back with a white then tinted flash (eyes, if any, shut) |
| jump | 8 at 12 | once | crouch, launch, apex, landing squash |

`all` is all six. Each clip can set its own length and speed as
`name:FRAMES@FPS`; `-f` and `--fps` set the clips that do not.

**Output.** Every clip shares one canvas, sized from the options and the
sprite size only, so tiles line up for every seed and body.

* `png`: one sheet with a row per clip.
* `strip`: the sheet plus Aseprite JSON with one frame tag per clip.
  One-shot clips are tagged with `"repeat": "1"`. The JSON also has an origin
  pivot at the feet, and per-clip events such as `contact`, `hit`, `launch`,
  `apex` and `land`.
* `gif` / `apng`: a looping preview per clip, named `<seed>_<clip>.gif`.

**Timing.** One-shot clips sample their timelines at
`(f + 1) / (F + 1)`, so they never repeat the rest pose. Frame `2f + 1` of a
`2F + 1`-frame version is exactly frame `f`. Clips play in place and never
move the root; the game moves the sprite. If a clip would touch the canvas
border, its motion is scaled down until it fits.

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
* **Skeleton creatures**: the flesh field skips every primitive and body part
  that provably cannot change the result at a point (exact lower bounds), so
  a sample evaluates fewer than two primitives on average. `--preset game`
  (six clips, 48 frames) takes about 13 ms per creature on one thread, and
  `--preset game-hd` about 240 ms.
