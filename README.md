# SpriteGenerator

Procedural pixel-art sprite generator based on cellular automata.

The original is a Godot 3 project (`project.godot`, `Generator/`, `GUI/`). This
repository also contains a C++20 port in `cpp/`, built with CMake, which
produces sprites in batch from the command line on many cores.

The C++ part also holds a second generator, for the ground the sprites walk
on: [tile sets](#tile-sets) that connect, top-down and in side view, with
their layout decided by cellular automata.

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

## Tile sets

`tilegen` makes pixel-art tiles that connect: grounds for top-down maps
(water, sand, dirt, grass, the floor of a forest, snow, ice, cobbles, planks,
cracked earth, lava, rugs, a mosaic, glazed tiles, roofs of thatch and of
shingles, hedges, a rampart of dressed stone; concrete, tread plate,
gratings, corrugated sheet metal, riveted iron, copper, the plating and the
lit decks of a station) and for side views (soil with turf, rock, brick,
platforms, a background wall, the rock at the back of a cave), with things
to scatter over them, from flowers to trees, in nine palettes and in biomes
of your own. Lines run
across the tiles in layers of their own (fences, railings, low walls of dry
stone, pipes, the conduits of a station, rails), and poles carry wires over
them. Buildings stand on the ground at the scale of the tiles (houses, town
walls, the halls of works, the modules of a station), each designed whole
from the rectangle a map gives it, and objects stand among them (crates,
barrels, street lamps, signs, goods, boilers, tanks, engines, and machines
generated whole from a seed; and things that are records in text, stacks of
volumes with a dress, of which a craft and a seed make a world's own
containers, lights, markers, monuments, machinery, vessels, instruments and
carts, and the hand-made kinds in its own way). The plants are records in text, a skeleton that
bears parts: fifty species are built in, a seed makes more, and you can write
your own (see [Plants as records](#plants-as-records)). Tiles are 32 x 32 pixels in full colour, with anti-aliased
edges where that helps; or 24 or 16 pixels, everything drawn again for that
size (see [Tile sizes](#tile-sizes)).

![A top-down map: a pond, a path, a cobbled square and a plank floor on grass](docs/tiles/coast.png)

![The water and its foam in motion](docs/tiles/coast_water.png)

Every picture in this section is written by `tilegen gallery --out docs/tiles`
and shown at its own size.

### Quick start

```sh
cmake -S . -B build && cmake --build build -j
mkdir out
# a classic set of the seven top-down grounds, with a tileset for Tiled
./build/tilegen set --stack top --out out
# a sample map, baked: sheets, tables, a map for Tiled
./build/tilegen bake --scene coast --out out
# another sample map: woods, in the frost
./build/tilegen bake --scene woods --biome frost --out out
# a town: its houses are cut into tiles of a layer of their own, railings and fences into theirs
./build/tilegen bake --scene town --out out
# a mine: tracks on sleepers, poles with wires
./build/tilegen bake --scene mine --out out
# a static set of a line: its 16 shapes and fittings, with an edge set for Tiled
./build/tilegen set --lines fence --design pickets --out out
# objects among the buildings: every kind with its choices, generated machines, the sample maps with them, the loops
./build/tilegen objects --out out
# the station: modules, and a yard of consoles, racks, antennas, a coil and machines fed by conduits
./build/tilegen bake --scene station --out out
# the same town on tiles of 16 pixels
./build/tilegen bake --scene town --tile 16 --out out
# a map of your own, in another biome
./build/tilegen bake --map docs/tiles/pond.txt --biome autumn --out out
# biomes and an archetype of your own: drawn on pieces of the sample maps; a village in one, in a style mixed by hand
./build/tilegen archetypes --archetypes docs/tiles/archetypes_sample.txt --out out
./build/tilegen bake --scene village --biome ember --style "mix storybook:1 tidy:0.6" --archetypes docs/tiles/archetypes_sample.txt --out out
# biomes from a seed: forty of them on a piece of the village; a village in one; the loose mode
./build/tilegen archetypes --generate 1-40 --out out
./build/tilegen bake --scene village --biome generated-42 --out out
./build/tilegen bake --scene town --freedom 1 --seed 3 --out out
# plants as records: every species, eight individuals each; forty plants from seeds; woods in a biome that grows plants of its own
./build/tilegen flora --out out
./build/tilegen flora --generate 1-40 --out out
./build/tilegen bake --scene woods --biome strange --archetypes docs/tiles/flora_sample.txt --out out
# things as records, and crafts: the built-in ones; forty crafts from seeds, and forty that lean round, low and ornate;
# the kit one by one; a town in one craft, a village in another, the works in a third
./build/tilegen craft --out out
./build/tilegen craft --generate 1-40 --out out
./build/tilegen craft --generate 1-40 --lean 0.9 0.2 0.5 0.9 0.5 0.5 0.8 --out out
./build/tilegen craft --parts --out out
./build/tilegen bake --scene town --craft "cut stone" --out out
./build/tilegen bake --scene village --craft generated-9 --out out
./build/tilegen bake --scene works --craft "brass engines" --out out
# rebuild every map from the written files, with code of its own
python3 cpp/tests/verify/check_tiles.py out
./build/tilegen --help
```

Two kinds of output are meant for use in a game:

* A **static set** (`tilegen set`) is one sheet with every tile of the pairs
  of grounds you name. A tile is found by a formula.
* A **baked map** (`tilegen bake`) is the tiles that one map needs, each
  once, with a table of which tile lies where, and the things that stand
  on that map.

The other commands (`top`, `side`, `more`, `dress`, `palettes`, `woods`,
`built`, `machine`, `buildings`, `architecture`, `lines`, `objects`, `craft`,
`archetypes`, `flora`, `hero`, `lab`) write sheets to judge the look by.

### Tile sizes

Tiles are 32 pixels square unless you ask for 24 or 16: `--tile 16` for
`tilegen set` and `tilegen bake`, or a line `tile 16` in a map. A tile is
about a metre whatever its size, so a house is as many tiles wide at 16
pixels as at 32. What changes is how many pixels everything has, and
everything is drawn again for that, not shrunk: at 16 pixels a cobble is a
stone of six or seven pixels with a joint of one, a tuft is two or three
blades, a row of planks four pixels high, a flower a pixel or two, the door
of a house a tile wide and a tile and a half high.

![A piece of the walled town at 16, 24 and 32 pixels to a tile](docs/tiles/sizes.png)

* The staging scales with the tile: the band a tile knows of its neighbours
  is a quarter of the tile (8, 6 or 4 pixels), and the drawing rules keep
  their reach within it, so the tiles of every size fit together. Tiles of
  16 pixels are not anti-aliased, and nor are the things and buildings drawn
  for them, as pictures that small are drawn by hand; tiles of 24 are
  lightly (runs of three pixels only).
* The lengths of the drawing rules are tuned for 32 pixels and scaled (rims,
  shadows, the shallows and the foam, the bands of wet earth, the faces of
  raised ground), or chosen for each size where a scaled one would not do:
  motifs (flowers, pebbles, twigs, cracks), lattices (planks, shingles,
  flags, the panels of a mosaic, the plates of the machine age repeat with
  the tile at every size), the battlements of a rampart, the windows of a
  timbered wall.
* Small things shrink less than the tile: the stones of the cobbles, the
  clumps of a crown, the spacing of tufts and flowers. A small tile is not
  a speckle of single pixels.
* Water's wave repeats every tile sideways and every half tile down at every
  size, lava's every tile; the lights of a deck still come round in eight
  frames.
* Buildings and the things of the detail layer are drawn for the size of
  the tiles of their map, and things are scattered as thickly to a tile. A
  building takes as many tiles at every size, so a map that is right at one
  size is right at all. What would be noise at 16 pixels is drawn simpler
  there: the frames of windows of one ring, the arches over them bands
  without their voussoirs, a small window (a dormer's) one pane, the lead of
  a valley a pixel wide, a course of a roof's slope to the east or west four
  columns or more.
* The side view too: the turf and its overhang, the courses of brick, the
  planks of platforms, the back of a cave, and the things that grow or hang
  there.
* Lines too (see Lines, below): a fence post is 21 pixels high at 32, 16 at
  24 and 11 at 16, where it is two pixels wide and a rail is one; the node of
  a line lies as low in its tile at every size, and the pulses of a conduit
  still run in eight frames.

32-pixel tiles are drawn as they were before the setting came, pixel for
pixel. The checks run at all three sizes.

### What connects, and how

A map gives every **corner** of its tiles a ground. A tile shows the four
grounds at its corners, so two grounds give 16 tiles (the layout that Tiled
calls a corner terrain set). Grounds lie in a **stack**: a ground higher in
the stack covers the lower ones along a border of its own shape.

| stack | view | grounds, from the lowest |
| --- | --- | --- |
| `top` | top-down | deep water, water, sand, dirt, grass, cobble, planks |
| `raised` | top-down | the same, and a plateau: grass that stands above the rest and shows a face to the south |
| `village` | top-down | water, dirt, grass, cobble, planks, rug, second rug, roof (thatch) |
| `badlands` | top-down | lava, dirt, cracked earth, cobble, mesa (raised) |
| `woods` | top-down | water, dirt, forest (the floor of a forest), grass, cobble, hedge (it stands nine pixels high, on a front of its own leaves) |
| `town` | top-down | water, dirt, grass, cobble, mosaic, glazed (tiles), rampart (a low wall of dressed stone with battlements, raised), roof (a low roof of shingles on a half-timbered wall, raised) |
| `winter` | top-down | water, ice, dirt, grass, snow, cobble |
| `works` | top-down | water (a canal, with straight banks), dirt, concrete, tread (plate), grating, iron, shed (sheet metal on cast walls, raised), hall (copper on riveted iron, raised) |
| `station` | top-down | grating, hull (plating), deck (with lights; it moves), tread, bulkhead (the housing of a machine, raised) |
| `side` | side | air, soil (with turf on top), deep soil, rock, brick |
| `wall` | side | air, a background wall, cavern (the rock at the back of a cave) |
| `platform` | side | air, a wooden platform |

A side view is drawn in layers: the wall, then the terrain, then the
platforms. The tiles of a side view are transparent where the air is.

**Classic and rich matching.** In a classic set every border crosses the
edge of a tile in the middle of that edge. Any two tiles fit, but coasts come
out as steps. With rich matching every corner of the map also has a **code**
(one of four by default, one of six in side view). The code says where the
borders around that corner cross the edges of the tiles, and which stones or
tufts lie across them. Tiles fit where they share a corner and its code, so
coasts wind, cobbles are whole across the edges of tiles, and a patch of
grass does not repeat every 32 pixels.

![One map, classic and with rich matching](docs/tiles/matching.png)

**Motion.** Water, lava and the lights of a deck loop in 8 frames of 120 ms
each. A tile moves if one of its grounds does.

**Things.** The detail layer of a biome has 315 pictures with alpha (more
or fewer if the biome grows plants of its own), placed by the terrain:
boulders, stones, tall and dry grass, flowers, lily pads, reeds, puddles,
leaves, mushrooms and the plants of the biome top-down; tufts, flowers,
toadstools, stones, vines, creepers, roots, hanging moss, dripstone and the
same plants in side view. Rocks, and the plants that stand in the snow, have
snow on them.

**Plants.** A plant is a record in text, a skeleton that bears parts, and
a biome grows the species it names (see
[Plants as records](#plants-as-records)). A mass of leaves is not shaded as
a ball: it is a bunch of leaf clusters, each in one flat tone, lit from the
upper left, with shade between the boughs. A biome that says nothing of its
plants grows the four known kinds, broadleaved trees, pines, bare trees and
bushes, eight individuals of each, small and large, and every built-in biome
has its own mix of them (the pine coast has mostly pines, frost and the
ashlands have dead trees). On grass, plants stand in groves. On the ground
`forest` those that make a wood stand thick: paint that ground where a wood
should be. A tree is drawn over what lies behind it, so nothing small is put
where a crown would hide it. In side view a tree grows only under the open
sky, and stalactites and stalagmites grow on the rock of caves.

Top-down, the plants and the things of the detail layer stand in the view
of what stands (see Buildings). The skeleton of a plant is grown in three
dimensions and shown through that view: its depth counts half, its height in
full, so an arm toward the viewer ends lower on the picture and shows half
as long. A mass that is round in its north-south section shows 0.79 as many
rows tall as a view with the ground in full would, so the middles of its
clusters lie that much nearer its middle, each cluster as large as it is. A
tree stands as tall, its top where it would be, and shows a little more
trunk; a bush, which stands on the ground, shows less tall. The lower edges
of tiers, the front halves of level circles, sag half as far.
Shadows fall by the light of the poles: every cluster of a mass casts its
own from where it lies, tiers as the cone or the discs they are, a stem and
every limb from their heights. Rocks, grass, flowers and the
rest were drawn with their tops about half as deep as they are wide, which is
how the view shows them, and stay so. A hedge is ground of the map: its top
is the ground the map gives it, and its front stands as tall as it is.

![Woods: trees stand thick on the floor of a forest, and in groves on the grass](docs/tiles/woods.png)

A hedge is a ground like any other, so hedges can be drawn in any shape. The
sample map `maze` is a hedge maze laid out by an automaton (see the table of
automata below). The sample map `cave` is a side view with a cave under a
hill: the back of the cave is a layer of its own, behind the terrain.

![A hedge maze in autumn](docs/tiles/maze_autumn.png)

![A cave in side view, with dripstone](docs/tiles/cave.png)

**Built grounds.** The stack `town` has the grounds of a town. A square of
mosaic is laid in panels with a figure in each, and glazed tiles have
figures of their own. Two of its grounds stand nine pixels high, which at
the scale of the houses (see Buildings, below) is knee high: a low wall of
dressed stone with battlements (along its north side one sees the tops and
backs of its merlons, along its south side their fronts), and the low roof
of a shed, of shingles (split wood, slate, clay, pantiles; some with
coloured shingles in patterns) on a half-timbered wall. Every built ground
comes in several designs; the seed picks one.

**Winter.** Snow lies in two whites with mounds that throw blue shadows; ice
is two blues with patches of rime and hairline cracks, and open water can lie
in its middle.

![Winter on the pine coast: a frozen pond](docs/tiles/winter.png)

**The machine age.** The stack `works` has a yard of concrete, a canal with a
quay of riveted iron, tread plate and gratings over pits, and two grounds
that stand nine pixels high (knee high at the scale of buildings): low sheds
under corrugated sheet metal and under copper. With the years iron and sheet
metal rust, concrete cracks, and copper turns brown and then green. The
stack `station` is plating, gratings over pits, the busy housing of machines
(a low bulkhead), and decks with loops of light set into them: each loop is
a circuit of Wireworld, its corners cut so that every cell touches two
others, with an electron every eight cells, so that the deck comes round in
eight frames. Every lattice of these grounds is that of the tiles moved by
half a tile: its seams lie where a straight border runs, so a floor that
ends there is made of whole plates. The sample maps `works` and `station`
stand halls and modules on them (see Buildings, below), and plant in their
yards (see Objects and machines).

![Works: halls of brick and iron with stacks; in the yard a boiler, a tank, an engine and machines fed by copper pipes; a canal with a quay](docs/tiles/works.png)

![A piece of a station in motion: the doors of modules whose lights run, a deck whose lights run as Wireworld, and its yard: a rack whose lights run, a coil whose arcs leap, a machine whose core glows, fed by conduits](docs/tiles/station.png)

**Biomes.** A biome is a palette and a set of habits (how much there is of
each kind of thing, whether snow lies on the roofs, whether the lamps are
lit): temperate, pine coast, autumn, frost, savanna, swamp, ashlands,
twilight, lagoon. The shapes stay the same. The first two are the worlds
whose colours were chosen one by one; every other biome is one of them
repainted, stuff by stuff. Each biome is a record of a few lines of text,
and you can write your own (see
[Biomes and archetypes of your own](#biomes-and-archetypes-of-your-own)),
or have a seed make one (`generated-42`: see
[Biomes and archetypes from a seed](#biomes-and-archetypes-from-a-seed-and-the-loose-mode)).

![One map in the nine biomes](docs/tiles/biomes.png)

**Weather.** Built grounds (cobbles, planks, brick, the mosaic, glazed
tiles, shingles, dressed stone, and the grounds of the machine age) come as
laid, worn or old: `--weather 0`, `1` or `2`. Stones go missing, tiles crack,
shingles fall, moss comes, iron rusts, copper turns green.

The stack `village` in autumn, `badlands` in the ashlands, and the three
layers of a side view at twilight:

![A village in autumn](docs/tiles/village_autumn.png)

![Badlands in the ashlands](docs/tiles/badlands_ashlands.png)

![A side view at twilight](docs/tiles/side_twilight.png)

### Styles

A seed lays a map out, and it also chooses a style: how the artist who drew
the tile set saw the world. Two seeds of one biome give tile sets that could
be the work of two artists for one game. A style leans on five axes:

* lush or dry: deep, rich greens and long blades, or pale yellowing greens,
  red earth, short blades and more stones;
* tidy or wild: calm grass, few small things, large cobbles and borders that
  wander little, or busy grass, small rough cobbles and wandering borders;
* cool or warm: every hue turned toward blue (more pines, and more of every
  plant that bears tiers) or toward gold;
* soft or bold: close tones, light shadows and faint rims, or tones far
  apart, deep shadows and strong rims, bevels and contours;
* muted or vivid: earthy colours, or strong ones.

Each style leans much one way on one axis, clearly on a second, less on a
third and a little on the other two, so that every style is a look of its
own. The archetypes and the axes are records, like the biomes; a style can
also be mixed by hand from them, and from archetypes of your own: `style mix
lush:0.6 tidy:0.4` (see [Biomes and archetypes of your
own](#biomes-and-archetypes-of-your-own)). A biome stays itself in every
style (frost stays pale, autumn gold, the ashlands dark, snow white, lava
aglow), shadows stay in two steps and tones in bands, most of a map stays
calm, and the tiles of a set all have its style, so they fit together as
before.

A map that says `style 12` is drawn in the style of seed 12 whatever its own
seed, so it keeps its look while a new seed lays it out anew; `style classic`
is the look from before there were styles (the style of seed 0). Without the
line a map has the style of its seed. A map that says `freedom 0.5` loosens
the style of its seed (and its biome): the ranges of the knobs widen and the
seed's own archetype joins the blend (see
[the loose mode](#biomes-and-archetypes-from-a-seed-and-the-loose-mode)). `tilegen bake` and `tilegen set` take
`--style 12`, `--style classic` or `--style "mix lush:0.6 tidy:0.4"`, and the
JSON of a baked map says its style. In C++ it is `Tint::style` (-1 the
seed's, 0 classic, k the style of seed k, below -1 a registered style such as
a mix), and `style_of(tint)` says what a style does (`tiles/style.hpp`). The
pictures above are in the classic style; `style_choice` and `style_maps`
check that the classic style is the old look to the bit, that each of the
styles of forty seeds is far from it on a contact sheet and stays within
bounds, and that their tiles fit at every size.

![One map in the classic style and in the styles of eight seeds](docs/tiles/styles.png)

### Biomes and archetypes of your own

What a world looks like and where a style leans are records, a few lines of
text each, and you can write your own. There are three kinds:

* A **biome** is what the world is: which of the two worlds it is painted
  over (`temperate` or `pine coast`, whose colours were chosen one by one),
  what becomes of the colour of every stuff (grass, water, stone and
  seventeen more), how much there is of each kind of thing, and its sky.
* An **archetype** is a lean of style: where it turns the knobs of a style,
  all the way (a factor for a knob that scales, an offset for the others).
* An **axis** is a pair of opposite archetypes. The style of a seed leans on
  every built-in axis (see [Styles](#styles)); a style can also be mixed by
  hand.

The nine biomes, ten archetypes and five axes that are built in are written
in this form, in one text compiled into the library: `tilegen archetypes
--print` writes it as it is, with a note at the top that explains every line
a record may have (it is also `docs/tiles/archetypes.txt`). Records of your
own look like this (the first two are from the sample, below):

```
# A line that starts with # is a note; blank lines are skipped.
define biome ember
note red grass, slate earth, mint water, golden crowns, lime flowers
world pine coast
sky 0.42 0.06 250  0.8 0.09 50
grass hue 20 spread 1.2 light minus 0.03 chroma times 1.35
moss hue 12 chroma times 1.2
leaf hue 80 light plus 0.12 chroma times 1.1
bloom hue 100 spread 0.2 light plus 0.06 chroma times 1.2
water hue 165 light plus 0.12 chroma times 0.9
earth hue 255 light minus 0.06 chroma times 0.7
sand hue 85 light plus 0.04 chroma times 1.1
end

define biome late autumn
like autumn
note autumn at its end: crimson leaves, more trees bare
leaf hue 20 spread -1.8 light minus 0.02 chroma times 1.2
plenty bare tree 5 120
end

define archetype legend
note warm light, flowers everywhere, round cobbles, big soft crowns
mood 4
flowers 2.5
cobble_round 1
clump 1.3
end

define axis tale legend dry
```

The lines of a biome, in any order but `like`:

| line | what it says |
| --- | --- |
| `world W` | the world it is painted over: `temperate` or `pine coast` |
| `like NAME` | first, if at all: it starts as a copy of that biome (its world, stuffs, habits and sky); the lines after it replace what they name, a stuff line all of that stuff, a `plenty` line that kind |
| `sky HIGH LOW` | its sky in side view, high up and low down: each `#RRGGBB`, or OKLCh lightness (0 to 1), chroma and hue; left out, its world's |
| `STUFF ...` | what becomes of the colours of a stuff (below); a stuff without a line keeps its world's colours, bit for bit |
| `plenty KIND TIMES [WIDER]` | so many times as much of a kind of thing as its world has (0: none); things lie in drifts, and `WIDER` (a whole number, of 1024) widens them. The kinds are those of the detail layer: boulder, stone, tall grass, dry grass, flowers, lily pads, reeds, puddle, leaves, mushrooms, tree, pine, bare tree, bush, tuft, toadstools, vine, roots, hanging moss, creeper, stalactite, stalagmite; and every plant by its name (built in, `generated-N`, or defined before the biome) |
| `grows NAME [SHARE]` | a plant that grows in it (see [Plants as records](#plants-as-records)), `SHARE` times as much of it as its record says (0: none of it, which takes a plant out of what `like` brought). A biome without such a line grows the four known kinds: tree, pine, bare tree, bush |
| `snowfall on` | snow lies on roofs, walls, objects and poles, as in the frost |
| `lamps lit` | windows, lamps and screens are lit, as at twilight |
| `note TEXT` | a line about it |

The stuffs are grass, moss, water, white (foam, glints, white petals,
shells), earth, sand, stone, wood, straw, brick, bloom (petals, the caps of
toadstools), litter (fallen leaves), dye (wool, paint, glass), glow (lava,
lights), gloom (the wall in the background, soot), leaf (the leaves and
needles of plants, hedges), snow, ice, metal and rust (rust, copper, brass). A stuff has several
colours (the lawn has sunlit grass and grass in cool shade, a floor boards of
several woods); its line says what becomes of all of them, with any of:

| part | what it does |
| --- | --- |
| `hue H` | the middle of the stuff's hues turns to H degrees, and the others keep their distances from it: `grass hue 300` is violet grass, still lighter and yellower in the sun |
| `from F` | where that middle lies; left out, where the stuff lies in the biome's world (the table below) |
| `spread S` | those distances, times S: below 1 closer, above 1 further apart, 0 all one hue, below 0 turned over |
| `light times K plus D` | the lightness (0 to 1) times K, plus D (or `minus D`); either part may be left out |
| `chroma times K plus D` | the chroma, the same way |
| `tint A toward H` | then so much chroma (A, such as 0.02) of hue H is mixed in: what is nearly grey takes that hue, what has a colour of its own leans toward it |
| `contrast K` | the steps of lightness between its tones, times K |

What a line leaves out stays as in its world, and a factor (`times`,
`contrast`) is above 0. Where the middle of each stuff lies, in degrees:

| stuff | temperate | pine coast | stuff | temperate | pine coast |
| --- | --- | --- | --- | --- | --- |
| grass | 136 | 153 | brick | 33 | 25 |
| moss | 124 | 146 | bloom | 350 | 350 |
| water | 240 | 218 | litter | 60 | 59 |
| white | 205 | 205 | dye | 25 | 38 |
| earth | 55 | 42 | glow | 52 | 58 |
| sand | 88 | 78 | gloom | 285 | 265 |
| stone | 255 | 62 | leaf | 148 | 162 |
| wood | 70 | 46 | snow | 245 | 222 |
| straw | 82 | 78 | ice | 226 | 208 |
| metal | 245 | 215 | rust | 48 | 40 |

Where a built-in biome turns a stuff, it turns it from there; the rest is the
hue of the main ramp of the material that is most of that stuff: foam for
white, the first stone of the cobbles, the main board of the planks, the
first straw of the thatch, the red of the rugs, the glow of the lava, the wall
in the background, snow, ice, tread plate for metal, new copper for rust;
fallen leaves, which have no one material, lie at the middle of their ramps.

An archetype says `note TEXT`, `like NAME`, and a line `KNOB VALUE` for each
knob it turns; a knob it does not name stays at rest. The knobs are the
colours of each family of stuffs (`greens.hue`, `greens.chroma`,
`greens.light`, `greens.contrast`; the same for `soil` and `stone`, with
`stone.tint`; hue, chroma and light for `wood`, `water` and `brick`; hue and
chroma for `metal`, `dye` and `bloom`; `rust.chroma`), the colours of every
family (`mood`, `light`, `chroma`, `contrast`), the values (`shadow`,
`relief`) and the character (`masses`, `tone_spread`, `blades`, `tufts`,
`flowers`, `pebbles`, `grit`, `shells`, `twigs`, `cobble_size`,
`cobble_round`, `wander`, `trees`, `rocks`, `grasses`, `dry_grass`,
`water_plants`, `conifers`, `bushes`, `clump`). The note at the top of
`tilegen archetypes --print` gives each with its range, and says which scale.

Names are small letters, digits, `-` and `_` (a biome's may have single
spaces). A record may not take the name of a built-in one; a copy of a
built-in record, as `--print NAME` writes it, is that record and adds
nothing. A name defined again with the same content is fine, with other
content it is refused. Every mistake is refused with its line: an unknown
key, stuff, knob, world or kind of thing (the error lists the known ones);
a number that is not one, or not finite; a factor at or below 0; a record
without `end` or a biome without `world`; a name defined twice differently;
an axis whose ends are not archetypes; a `like` that names nothing. Numbers
are read without the locale, and written as the shortest text that reads
back as the same number, so a record read, written and read again is the
same record.

**From a file.** `--archetypes FILE` (as many times as you like) works with
every command that draws. The biomes of the files join the built-in ones:
`--biome ember` finds one, `palettes`, `woods`, `built`, `machine` and
`buildings` draw them with the others, and a mix finds the files' archetypes.

**In a map.** A map may hold the same `define ... end` blocks, anywhere among
its other lines, so a record can be pasted from a file into a map or the
other way round. A map's records belong to it: two maps may each define a
biome called `dream`, differently, and each is drawn in its own. A map that
names a record of a file given with `--archetypes` carries it from then on:
`write_map`, and the text that `bake --scene` writes, hold every record the
map uses that is not built in, so the map reads back on its own and draws
the same, with the file or without it.

**Styles mixed by hand.** `style mix lush:0.6 tidy:0.4` in a map, or `--style
"mix lush:0.6 tidy:0.4"` on the command line: the turns of the archetypes
named, blended with those weights as a seed blends them (in logarithms for
the knobs that scale), without the seed's own moves. A weight is above 0 and
at most 2 (above 1 goes past the archetype); every knob stays within its
range, and the families of things stay calm as in every style. The order of
the parts does not matter, and archetypes of your own may take part. The
JSON of a baked map says the mix as the map does (`"style": "mix lush:0.6
tidy:0.4"`), and so does the map written back; `style 12`, `style classic`
and no line are as before.

**`tilegen archetypes`** writes `archetypes.png` (a piece of the village in
each of the ten archetypes alone, `mix NAME:1`, beside the classic style, and
in those of the files given),
`mixes.png` (from lush to dry in five steps, and two mixes of three), and for
every biome of the files given its coast, village and town at 32 and 16
pixels. `--print` writes the built-in records as they are in the source,
`--print NAME` one record in its canonical form (built-in, or of a file
given), ready to paste, and `--check FILE` reads a file and lists its
records (and, for each biome, the rules of legibility it breaks, if any: see
below), or says its first mistake and the line.

**The sample.** `docs/tiles/archetypes_sample.txt` holds three biomes that
have no equal on earth, each kept legible at 16 pixels (the grounds that meet
stay apart in lightness or in hue, the flowers are brighter and stronger in
colour than the grass, the crowns stand off the lawn): violet grass on teal
earth by amber water (`amethyst`), red grass on slate earth by mint water
(`ember`), cyan grass on rose earth by gold water, with snow on the roofs
(`cyan heath`); then `late autumn`, made like autumn with two lines changed;
and an archetype, `storybook`. Below, each biome on a piece of the village
and of the town, and the village and the town in `mix storybook:1
tidy:0.6`:

![The sample biomes on a piece of the village and of the town, and a mix with the sample archetype](docs/tiles/custom.png)

In C++ (`tiles/archetypes.hpp`), `read_records` and `write_record` read and
write the text, `register_biome` gives a record its number for `Tint::biome`
(the built-in biomes are 0 to 8, and the same record always gets the same
number), `mix_style` gives a mix its number for `Tint::style` (below -1: a
registered style), and `MapSpec::records` and `MapSpec::mix` are what a map
carries.

### Biomes and archetypes from a seed, and the loose mode

A seed can make a biome of its own, by abstract rules rather than from a
real place, so that it may have no equal on earth: violet grass on teal
earth by amber water. A map says `biome generated-42`, the command line
`--biome generated-42`. Strange is welcome; muddy is not. Every generated
biome keeps to the rules of legibility below as a map of its own seed draws
it; they are measured on what is drawn.

**The rules of legibility** (`tiles/legibility.hpp`) are measured on the
inks that a tint gives, its biome in its style: the key colours of the
grounds (the middle tone of each main ramp), of the things that stand on
them and of the shade, never on the record that made them. So they hold
for a biome however it was made, and a failure names the rule and the
stuffs it is about ("grounds apart: grass and earth: lightness 0.031
apart ...").

| rule | what it asks | threshold |
| --- | --- | --- |
| grounds apart | the grounds that meet on the stacks and the sample maps (grass and earth, grass and sand, grass and water, earth and water, sand and water, earth and cobbles, grass, earth and water against the floor of a forest, grass, earth and ice against snow, ice and water) differ in lightness, or in colour with enough chroma on both sides; water counts by its body or by its shallows, which lie along every bank | lightness 0.045 apart (OKLab L), or colour 0.055 apart (the distance of a and b) with a chroma of 0.03 on both sides |
| accents stronger | the flowers (yellow and pink) and the caps of toadstools: the strongest has more chroma than the grass, and each stands apart from it | the strongest at least 0.85 times the chroma of the grass; each at least 0.08 from it (OKLab distance) |
| masses calm | grass, earth, sand, cobbles and water have a calm chroma | at most 0.21 |
| ramps dark to light | the key ramps (26 of them: the three greens of the lawn and its two flowers, the earth, sand, water and shallows, four cobbles, the floor of a forest, snow, ice, the crowns, planks, the caps) run dark to light, every step lighter than the one before; the steps of the wider side of the middle show at 16 pixels; never black, never white at the ends | every step of the wider side at least 0.02; a span of at least 0.17; the darkest at least 0.08, the lightest at most 0.99 |
| crowns off the lawn | the shaded clumps of the crowns of trees and bushes stand apart from the lawn | lightness 0.04 apart, or colour 0.055 with 0.03 of chroma |
| shade darker | the shadow of a thing, as it falls (its two steps of alpha), is darker than every ground it falls on (grass, earth, sand, cobbles, planks, snow, ice, water) | 0.015 darker under the thing, 0.006 at its fringe |
| one light | the drawing gives one light; this checks that nothing undoes it: no ramp of any material is lighter in its shadow tone than in its light | above 0 |
| calm dominates | the five families of things that a style asks for stay calm, as every style keeps them; a biome's habits are no busier than the busiest hand-made one | the mean of the logarithms (base 2) of the families at most 0.05, of the habits at most 0.5 |

The thresholds were calibrated on the hand-made biomes: the nine built-in
ones and the three of the sample (amethyst, ember, cyan heath) pass every
rule in the classic style and in the styles of the seeds 1 to 10, with these
least margins (in the units of each rule: OKLab lightness, distance or
chroma; a logarithm for calm):

| rule | classic style | styles of seeds 1 to 10 |
| --- | --- | --- |
| grounds apart | 0.021 (twilight: grass and earth) | 0.0096 (twilight, style 4: grass and earth) |
| accents stronger | 0.043 (savanna: its yellow flowers) | 0.012 (autumn, style 10: its caps of toadstools) |
| masses calm | 0.051 (lagoon: its grass) | 0.011 (lagoon, style 6: its grass) |
| ramps dark to light | 0.014 (pine coast: its snow) | 0.006 (lagoon, style 7: the light end of its bleached sand) |
| crowns off the lawn | 0.024 (twilight) | 0.012 (twilight, style 6) |
| shade darker | 0.019 (ashlands: on its earth) | 0.006 (ashlands, style 10: on its earth) |
| one light | 0.089 | 0.074 |
| calm dominates | 0.05 (the classic style itself) | 0.073 (the habits of the swamp) |

Twilight (its grass by its earth; its crowns, of the colours of its lawn,
by their shade), the swamp (its grass by its sour water and its sand),
autumn (its caps of toadstools by its gold grass), lagoon (its vivid grass)
and the ashlands (black sand by dark water, by its shallows; shadows on dark
earth) set them; looser thresholds would let muddier worlds pass.

**How a biome is made.**

* A scheme of colour harmony from the seed, and a key hue: analogous (the
  key and its neighbours, 26 to 40 degrees either way), complementary,
  split-complementary (the two neighbours of the key's opposite), a triad or
  a square. The greens (grass, moss, leaves) take the key. The soil (earth,
  sand, fallen leaves, straw) and the water (and ice) take other hues of the
  scheme; wood follows the soil; brick (roofs of clay tiles, walls) takes a
  hue other than the key, so that a roof stands off the lawn; stone stays
  nearly grey, tinted toward a hue of the scheme, and so do metal and the
  wall of a background; the accents (the flowers, the caps of toadstools,
  dye) are set against the greens: the hue of the scheme furthest from the
  key, or the key's opposite. A third of the biomes have crowns of another hue
  of the scheme.
* A plan of lightness that keeps the grounds that meet apart, one of three:
  sand light, grass in the middle, earth darker and the water darker still;
  the water light, between the grass and the sand; or a dark lawn on pale
  earth, the water dark. The gaps widen where the hues of the grass and the
  soil are near (an analogous scheme tells them apart by lightness alone).
  Crowns lie darker than the lawn (further when they are of its hue). The
  masses are calm (grass chroma 0.07 to 0.155, but at least 0.11 for greens
  of the yellows and the olives, which with less read as mud rather than as
  gold or lime; earth 0.04 to 0.1, sand 0.03 to 0.085, water 0.05 to 0.13)
  and the accents strong (0.18 to 0.24).
* Each stuff then gets the shift that brings its middle there: `hue`, `light
  plus` (and `times`, to widen the steps between its masses), `chroma
  times`, so that the stuff keeps its own differences: the sunlit grass stays
  lighter and yellower than the grass in shade. For that the library knows
  where every stuff lies in lightness and chroma in each world
  (`stuff_light`, `stuff_chroma`), as it knows its hue; `archetypes_generated`
  checks that table against the materials.
* Habits: more of two or three kinds of things (1.6 to 3 times), fewer of
  two or three others (none, or 0.15 to 0.6), calm as a whole (what there is
  more of weighs no more than what there is less of). Snow lies on the roofs
  now and then where the world is cold and light (its grass of the blues, its
  water or its sky too: 4% of the seeds); lamps are lit where the sky is a dusk
  (13%). Its sky takes hues of the scheme.
* A note in words from the colours as they are drawn: "violet grass, cyan
  earth, dark lime water, green flowers, dark violet crowns" (seed 1).
* Legible by construction, and checked anyway: the rules are measured on its
  inks in the classic style and in the style of its seed. What fails is
  repaired by moving lightness apart (the chroma of the accents and the
  masses, the hue of the accents away from the grass); if eight rounds are not
  enough, the biome is drawn again from a fork of the seed. Of 1000 seeds,
  972 kept their first draw as it was, 28 were repaired (34 rounds in all),
  none had to be drawn again, and every one passes every rule in the classic
  style and in its seed's. Every scheme comes (180 to 212 times) and the hue
  of the grass covers the circle. A biome so made has no puddles where its
  water is dark (a dark puddle with its glint reads as an eye).

**In a map of another seed.** A generated biome is measured, and repaired,
as a map of its own seed draws it: in that seed's style and in the classic
one. So `biome generated` (the biome of the map's own seed) keeps the rules
in a map without a `style` line, and in one that says `style classic`. A map
of another seed that names the biome (`biome generated-11` in a map of seed
8) draws it as it is, as it draws a hand-made biome, in its own style, and
there a rule may give a little: of the 1980 looks of the biomes of the seeds
1 to 100 in the styles of the seeds 1 to 20 (each but its own), 50 break a
rule, none by much. In 33 the strongest flower has 0.69 to 0.85 times the
chroma of the grass (a style that mutes the flowers and strengthens the
greens), in 13 ice and snow lie 0.027 to 0.044 apart in lightness, in 5 the
shadow on dark water is 0.009 to 0.014 darker than the water. The loose mode
(below) measures and repairs every biome for the map that draws it.

**Names.** The generated biome of seed N is `generated-N`. That name belongs
to the generator: a record of your own may not take it, nor `generated` or
`generated-` and anything (a record that is the generated one itself, as
`--print` writes it, adds nothing). A map says `biome generated-42`, or
`biome generated` for the generated biome of its own seed; on the command
line `--biome generated-42`. Its world (temperate or pine coast) comes from
the seed too. `tilegen archetypes --print generated-42` writes its record,
ready to edit and keep under a name of your own, or a record of your own can
start `like generated-42` and change what it likes.

**Archetypes from a seed.** `generated-N` is also an archetype: a lean of
style from seed N, three or four knobs turned strongly (most of the way to
their wide limits, below) and four to six a little. It can be mixed like any
other (`style mix generated-7:1 tidy:0.5`; a mix keeps every knob in its
range) and printed.

**The loose mode.** `freedom 0.5` in a map (or `--freedom 0.5`) loosens the
biome and the style; `freedom 0.25 0.75` (`--freedom "0.25 0.75"`) the biome
and the style apart. Each goes from 0, today's look to the bit, to 1.

* The biome at freedom B blends toward the generated biome of the map's
  seed, painted over the same world, by B: every field of every stuff shift
  (the hues the short way round, `from` included), the habits in logarithms,
  and the sky; snowfall and lamps come from the nearer end. At B = 1 it is
  that generated biome: only the rules remain of the biome it was. The blend
  is repaired by the rules as a generated biome is (in the classic style and
  in the map's own), registered, and named after how it was made ("autumn,
  freedom 0.5, seed 42"). With a loose style, even at B = 0 a biome that the
  loose style would make break a rule is repaired. Of the 3600 loose biomes of
  the nine built-in ones over 100 seeds at freedom 0.25, 0.5, 0.75 and 1 (each
  in its loose style), 327 were repaired and 15 drawn again from a fork of
  the seed.
* The style at freedom S is the seed's style blended as before, plus the
  seed's generated archetype at weight S. Every knob's range widens toward
  its wide limits as S grows (in logarithms for a knob that scales), and the
  seed's own moves grow, to three times as far at S = 1. The wide limits keep
  the rules within reach: the chroma of the masses widens only downward
  (greens 0.6 to 1.25), that of the flowers hardly (0.8 to 1.3), light a
  little (each family -0.05 to 0.05, all together -0.07 to 0.07), hue much
  (greens and water ±60 degrees, stone ±90), the shadows only darker (0.65
  to 1.9), and the knobs of character most (tufts 0.25 to 3.2, flowers 0.2 to
  3.5, wander 0.35 to 1.9, trees 0.25 to 3.2); `tilegen archetypes --print`
  lists the ranges of today. A loose style is registered, and says how it
  was made in words that read back: "style 7 freedom 0.5".
* Freedom works with every biome (built in, generated or of your own) and
  with the style of a seed; with a mix or the classic style it loosens the
  biome alone. A map with `freedom` reads back from its text and draws the
  same, and the JSON of its baked map says `"freedom": {"biome": 0.5,
  "style": 0.5}`; a map without it says nothing of it, as before.

Twelve generated biomes on a piece of the village, in the classic style,
with their notes, and the village at freedom 0, 0.5 and 1 for four seeds
(both are written by `tilegen gallery` to `docs/tiles` with the other
pictures):

![Twelve generated biomes on a piece of the village, with their notes](docs/tiles/generated.png)

![The village at freedom 0, 0.5 and 1, for four seeds](docs/tiles/loose.png)

`tilegen archetypes --generate 1-40` draws the generated biomes of seeds 1
to 40 on a piece of the village at 32 pixels and at 16 (shown twice as
large), each with its name, scheme and note (`generated_1-40.png`), and lists
them; `tilegen archetypes --freedom` draws a piece of the village at freedom
0, 0.25, 0.5, 0.75 and 1 for six seeds, from temperate and from autumn
(`freedom.png`), and the town and the works at freedom 1 for four seeds
(`freedom_town_works.png`). Both draw on as many threads as the machine has
(`--threads N`), and the pictures are the same whatever their number.

In C++, `measure_rules(tint)` and `rule_failures(tint)` measure the rules
(`tiles/legibility.hpp`); `generate_biome(seed)` makes a biome (and says its
scheme, and how often it was repaired or drawn again), `generated_biome`
and `generated_archetype` keep them by seed; `loose_biome` and `loose_style`
(`tiles/style.hpp`) make the loose mode, and `MapSpec::freedom` is what a map
says of it.

### Plants as records

A plant of the detail layer is not a drawing of its own. It is a record in
text: a skeleton that bears parts. The code keeps a kit of parts that are
drawn well (stems and arms painted as tapering strokes or built as solids
with a cross-section; masses of leaf clusters, tiers of boughs, caps,
shelves, plates, pods, tubes, bells, spikes, orbs of threads; feet, marks,
fruit); a record says which of them a species has, how many, where, in what
proportions and in what colours. A record is written by hand or drawn from a
seed, and nothing in it has to be a plant that exists, nor a tree: a stem
wound as a spring, a perfect fork, a crown that is a cube, a closed ring of
leaf, a cage of bare arcs over a low bush; a giant fungus, a stack of caps, a
fluted column with square arms, a chain of pads, organ tubes, a cluster of
crystals with no stem, a stump that glows inside, a round body that floats
over the ground with its tentacles hanging. Seventy-four species are built
in. Four of them are the known kinds (`tree`, `pine`, `bare tree`, `bush`),
which are records like the others.

![The built-in species: a small, a middle and a large individual of each, at 32 pixels and at 16 shown twice as large](docs/tiles/flora.png)

**The model.** An individual is grown from the record and a seed, then
drawn.

* Sizes are in tiles (a tile is a metre across), so a record means the same
  on tiles of 16, 24 and 32 pixels. A set holds eight individuals of a
  species: two small ones, four in the middle, two large. Each is drawn for
  bare ground and with blades of grass before its foot, and a species that
  stands on snow is drawn snowy for it (snow on its tiers and on the tops of
  its masses).
* The **skeleton** is grown in three dimensions (across, depth, height) and
  shown through the view: top-down in the view of what stands, where depth
  counts half and heights in full, so an arm toward the viewer ends lower on
  the picture and shows half as long, and a wheel of level arms shows its
  tips on an ellipse twice as wide as tall; from the side, where depth does
  not show.
* **Stems**: one, or several from one foot that lean apart; or none (height
  0: what the plant bears stands on the ground itself). A stem runs
  straight, leans, bows, swings in waves, steps in a zigzag, winds as a
  spiral that passes before and behind its axis, or comes back to the ground
  as an arch. Its girth runs from a thread to more than a tile (it may be
  thicker than it is tall); it tapers, may swell (low: a bottle; at its top:
  a club), may have joints, and may run as beads (a chain of balls or of
  spindles), as drums (a stack, each narrower or wider than the one below,
  their tops showing), with a waist (an hourglass) or as a club.
* **Bodies that are not trunks**: a stem has a cross-section (round,
  square, flat, a ribbon or a board that may twist as it rises, ribbed, a
  star of ribs as a column cactus has, hollow, a tube open at its top, its
  dark inside and light rim showing) and a top (as a stroke ends, round,
  flat, open: a cup). Or it is a chain of flat pads, each grown from the
  upper edge of the one below, alone or forking. Arms have a cross-section
  of their own. A body that a stroke cannot show (square, flat, ribbed,
  hollow, beads, drums, a top that is not a point; and every pad) is built as
  a solid where it is three pixels thick at least; a thinner one is painted.
* **Feet**: roots (plain), flared, fins (buttresses), stilts (thin roots
  that arch from a way up the stem out and down to the ground around; the
  stem below them is gone), a bulb, a mound; or none at all: the plant
  floats a given gap over the ground, its shadow below it.
* **Arms**: none; a wheel from the top; whorls up the stem; alternately to
  the left and the right; a fork in two, again and again, by one angle and
  one shrink; or wild limbs grown by diffusion-limited aggregation, as the
  bare tree has them. An arm rises (or, below level, runs down and out),
  lies level, droops over a crest, or goes out level and turns straight up.
  A limb is as thick as what it carries: the arms of a wheel share the
  cross-section of the stem, the two arms of a fork that of their parent.
  None is drawn thinner than a pixel.
* **Order**: at `order 1` whorls stand at even steps, arms at even angles
  and forks by one angle, and the seed of an individual moves only its size,
  the phase of its arms around the stem, small bends, and which arm is a
  little longer. Lower, the seed moves the steps, the angles and the lengths
  as well, the more the lower; at 0 the plant is a tangle.
* Limbs are **painted** as tapering strokes along the skeleton, in bands of
  tone across their width, light on the side of the light, with streaks of
  bark along them or rings at their joints; the far ones first. A stem
  stands on roots.
* **Solids** (bodies with a cross-section, pads, the parts of the other
  kinds, fins, bulbs and mounds) are surfaces: a cross-section swept along a
  path, its radius running as the kind says, sampled finer than a pixel. A
  sample is put where it is nearer the viewer than what is drawn there, by
  the painter's own depth of every pixel (the one the painted limbs keep),
  so a limb before a cap hides it and a cap before a limb hides that,
  whatever was drawn first; tiers and masses come after, by the same depth.
  When all are put, each pixel is shaded from the normal of what shows
  there, in the bands of the one light from the north-west above (as the
  buildings and objects are), so that a flat face is one tone; the inside of
  a hollow dark, its rim light. (The class `Solids` of the buildings casts
  its rays from the ground, which the side view, where depth does not show,
  has none of, and its shapes are upright or straight, where a stem bows,
  waves and winds: the plants have a sampler of their own in
  `flora_solids.cpp`.)
* A plant **bears** up to six parts (the generator writes three), each at a
  place: on the top of each stem, at the tips of the arms, along the arms,
  around the stem, on the ground around the foot, or hanging under the tips
  (and under what sits there). A
  **mass** is a body of leaf clusters whose outline is a superellipse: a
  star of four points, a diamond, round, or a square with round corners;
  wider than tall or taller than wide; cut flat below or above; hollow, as a
  closed ring or open to one side. **Tiers** are boughs around a stem, or
  flat plates of leaf, in a profile (cone, column, lens, funnel, hourglass),
  close as in a pine or spaced so that the stem shows between them. All the
  masses of a plant are laid and lit together, the nearer over the farther,
  and they shade the limbs under and behind them. The **other kinds** are
  solids: a **cap** (a dome, a disc, a bell, a cone, a funnel open above, an
  umbrella with a brim; its rim turned under, in shade), a **shelf** (a half
  disc that stands out from a stem, on one side, alternately or in a
  spiral), a **plate** (a level disc: a table on a tip), a **pod** (a ball,
  an egg, a drop, a spindle, sitting on its place or hanging from it), a
  **tube** (upright and open above, straight or widening to a trumpet; a
  cluster of them of other heights), a **bell** (a tube that hangs mouth
  down, flared), a **spike** (a prism of three to eight faces with a point:
  alone, in a fan, or a burst in all directions, a star) and an **orb of
  threads** (thin rays from a point with a dot at the end of each: a seed
  head as large as a crown). Caps and plates around a stem are threaded on
  it: a stack. Any part may float a gap off what carries it. **Fruit** sits
  in the masses, on the tiers of a plant without masses, or at the ends of
  bare limbs. A plant may bear nothing at all.
* **Marks** lie on a body or on a part, in a colour of their own: streaks,
  rings, scales, spots, ribs, bands, thorns (short spikes on the outline),
  veins. Where a mark has a layout, an automaton decides it: bands by an
  elementary rule (cells along the body, a band round it where a cell is set
  after a few steps), spots by a rule that grows a cell beside each seed and
  a majority rule that rounds them, veins by aggregation from the foot. On
  small tiles their cells are larger: fewer, larger features.
* **Any colour on anything**: a body, a part, a mark, a foot and fruit each
  name a role: leaf, needle, bark, pine bark, pale bark, fruit, a flower's
  (white, yellow, pink, violet, red), and four that are no tree's: **glow**
  (lit from inside: brightest where it faces the viewer, banded toward its
  rim, a step brighter at dusk, in a biome whose lamps are lit, and shaded
  by nothing), **crystal** (hard facets: each face one tone by its angle to
  the light, a highlight on its edges toward the light; a round crystal is
  cut into facets), **flesh** (the caps and bodies of fungi) and **moss**.
  The biome paints the roles, so a species belongs to whatever biome grows
  it. The four new ones come from stuffs a biome already turns: glow from
  the flowers (`bloom`), lightened to a light; crystal from `ice`; flesh from
  `earth`, pale; moss is the moss's. So a biome of one's own paints them, and
  a generated biome, whose scheme turns every stuff, paints them with its
  scheme: glow with its accent, crystal with the hue of its water, flesh with
  that of its soil, moss with its greens.
* Shadows fall by the light of the poles, in two steps, from the heights of
  the limbs, the masses, the tiers and the solids. A cap, a plate or a shelf
  shades what lies under it, as leaves and tiers do. From the side nothing
  is cast on the ground. What floats casts its shadow from where it floats.

**A record.** In the format of the biomes and archetypes (`define ... end`,
`note`, `like NAME` first), read and written by the same reader and writer:

```
define plant parasol
note a tall bowed stem; a wheel of rising arms carries one broad crown, flat below
habit tree
height 1.15 1.6
stem girth 0.13 taper 0.35
course bow 0.1
arms top 6 8 long 0.5 rise 32
bears mass at top wide 1.5 tall 0.44 flat below 0.1 of leaf
bark plain of bark
on grass forest
thick forest
plenty 110
end
```

The lines of a plant, in any order but `like`, each at most once but `bears`
(up to six). What a record does not say is as in the last column:

| line | what it says | if left out |
| --- | --- | --- |
| `note TEXT` | what it is, in a sentence; it changes nothing | |
| `like NAME` | first, if at all: it starts as a copy of that plant (built in, `generated-N`, or defined before it), and the lines after it change the copy; a `bears` line of its own takes the place of all the parts copied | |
| `habit tree` or `shrub` | whether it stands among the trees (nothing small is put behind it, and in side view it wants the open sky) or among the bushes. A style weighs a plant by what it is: a shrub with the bushes (the knob `bushes`), a tree that bears tiers with the conifers (`conifers`), the others with the trees | `tree` |
| `height LO [HI]` | how tall a stem is, from foot to top, 0 to 3.2 tiles; the eight individuals spread over the range, and every other size of the record is that of an individual in the middle of it and goes with the height. `height 0`: no stem; what it bears stands on the ground itself (and its individuals are smaller and larger all the same) | 1.2 |
| `stems N [M] [spread S]` | N to M stems from one foot, nine at most, whose tops stand up to S tiles from the middle; the first is the tallest. Arches from one foot run each in its own direction | 1 |
| `stem girth G [taper T] [swell AT BY] [joints N] [RUN]` | the stem: its width at the foot (0.02 to 2 tiles: from a thread to more than a tile); how much of it it has lost at its top; a swelling AT that share of its height, where it is 1 + BY times as thick; N joints (to 24); and how its girth runs beyond that, one of: `beads N [spindles]` (a chain of N balls or spindles, 2 to 24), `drums N [by K]` (a stack of N drums, to 16, each K times as wide as the one below, 0.5 to 1.5, their tops showing), `waist K` (K as wide in its middle), `club K` (K times as thick at its top, to 5) | girth 0.14, taper 0.3 |
| `section KIND ...` | the cross-section of the stem: `round`; `square` (a corner toward the viewer); `flat [thin K] [twist T]` (a ribbon or a board K as thick as wide, twisting T turns as it rises, -4 to 4); `ribbed N [deep D]` (a star of N ribs, 3 to 16, grooves D deep); `hollow [K] [inside COLOUR]` (a tube, K of its girth open, its inside dark or of a colour of its own); `pads N [fork] [thick K]` (a chain of N flat pads, to 8, each grown from the edge of the one below; with `fork`, two from each, N levels to 5) | `round` |
| `top point` | how a stem ends: `point` (as a stroke ends; a solid narrows to a point), `round`, `flat`, `open` (a cup; a hollow stem is always open) | `point` |
| `foot plain` | how it stands: `plain` (roots), `flared [K]` (1 + K times as thick at the ground), `fins N [tall H]` (2 to 12 buttresses), `stilts N [from F]` (2 to 16 thin roots that arch from F of the way up out and down to the ground; the stem below them is gone), `bulb [K]` (K times as wide as the stem), `mound [K]` (K tiles wide), `floats GAP` (no foot: it floats GAP tiles over the ground); then `of COLOUR` for what the foot adds | `plain` |
| `course straight` | how the stem runs; or one of: `lean BY` (its top stands BY of its height aside), `bow BY` (its middle does, and the top comes back over the foot), `wavy BY [bends N]`, `zigzag BY [bends N]`, `spiral BY [turns N]` (to ten turns), `arch SPAN` (it comes back to the ground SPAN tiles away, 0.1 to 3.5; its height is that of its crest) | `straight` |
| `arms none` | no arms; or one of: `top N [M] long L [HOW]` (a wheel of N to M arms, 16 at most, from the top of the stem, each L tiles long), `whorls W [W2] of N [M] long L [from F] [shrink K] [HOW]` (W whorls, 8 at most, up the stem from the share F of its height, each a wheel of N arms, 12 at most, each next whorl K times as long), `alternate N [M] long L [from F] [shrink K] [HOW]` (N arms, 16 at most, to the left and the right in turn), `fork LEVELS long L angle A [shrink K]` (the stem forks in two at its top, A degrees to each side, and each arm forks again, six levels at most), `wild long L wide W` (limbs grown in a field L tall and W to each side: no two alike). `HOW` an arm leaves the stem: `rise DEGREES` (-80 to 89; below 0 it runs down and out), `level`, `droop D [crest C]` (it rises to a crest C of its length high, then hangs D of its length below where it starts), `square [up U]` (out level, then straight up U tiles). Last, `section KIND ...`: the cross-section of the arms, as the stem's (not pads) | `none` |
| `order K` | how strict the growth is: 1 strict, 0 wild (see above) | 1 |
| `bears mass WHERE wide W tall H ... of COLOUR` | a mass of leaf clusters, W wide and H tall (0.05 to 3 tiles each), with any of: `deep D` (as deep as wide if it does not say), `shape S` (the exponent of its outline, 0.6 to 10: below 1 a star, 1 a diamond, 2 round, 4 and more a square), `flat below B` and `flat above A` (cut off so far from its middle, in shares of half its height), `hollow K` (open in its middle over K of its width: a closed ring) with `open SIDE [G]` (open to `below`, `above`, `left` or `right` over G of its round: a horseshoe, a crescent), `shrink K` (of several up a stem or out an arm, each K times the size of the one before) | |
| `bears tiers WHERE wide W ... of COLOUR` | tiers of boughs, the widest W wide, with any of: `tall H` (how tall a stack over a top or a tip stands, or one tier on an arm is), `profile cone`, `column`, `lens`, `funnel` or `hourglass`, `spaced G` (G of each step is bare stem between two tiers), `plates` (flat plates of leaf, not boughs that end in points) | profile `cone`, close |
| `bears KIND WHERE [N [M]] wide W ... of COLOUR` | a part of the other kinds, each a solid, N to M at the place (to 24): `cap` (`dome`, `disc`, `bell`, `cone`, `funnel`, `umbrella`), `shelf` (`alternate`, `side`, `spiral`), `plate`, `pod` (`ball`, `egg`, `drop`, `spindle`; `hangs`), `tube` (`straight`, `trumpet`), `bell`, `spike` (`single`, `fan`, `burst`; `faces N`, 3 to 8; its length is `long L`), `orb` (`rays N`, 3 to 64); W wide and `tall H` (left out: by the kind, a cap half as tall as wide, a tube three times), `deep D`, `shrink K` | the first form; H by the kind |
| `... float G` | any part floats G tiles (to 2) off what carries it: up from a top, out from a tip, down from what it hangs under | 0 |
| `... marks KIND [N] in COLOUR` | a mark on a part, as on the body (`marks` below) | none |
| `bears nothing` | it bears no parts (which takes away those that `like` brought) | |
| `fruit N [on K] of COLOUR` | N fruit (1 to 24, on tiles of 32; fewer on smaller ones) on K of the eight individuals, of any colour | none |
| `bark streaks` or `plain`, `of COLOUR` | the skin of its body (stems, arms, pads, stilts), with streaks along it or plain, of any colour: `bark`, `pine bark`, `pale bark`, or a stem of leaf, of a flower's colour, of crystal, glowing | `streaks of bark` |
| `marks KIND [N] in COLOUR` | a mark on its body: `streaks`, `rings`, `scales`, `spots`, `ribs`, `bands`, `thorns`, `veins`; N how many (rings, bands, ribs, thorns, veins) or how dense (streaks, spots, scales), by its size if left out; `marks none` | none |
| `on GROUNDS` | the grounds its foot may stand on, top-down: `grass`, `forest`, `dirt`, `sand`, `cracked`, `snow`. In side view it grows from the turf, and from bare earth too if it stands on dirt, sand or cracked earth | `grass forest` |
| `thick GROUNDS` or `thick nowhere` | where it stands thick: three times as many, and nearly everywhere, not in its drifts alone | `forest` |
| `plenty TOP [SIDE]` | how many of a thousand candidates on its ground become one of it where its drift is full, top-down and in side view | 100 140 |
| `drifts TOP [SIDE]` | plants stand in drifts, where a field that wanders over the map is high; below this value of its field (of 1024) there is none of it. Every species has a field of its own, by its name | 800 680 |

`WHERE` a part sits: `at top` (one on each stem), `at tips` (one on every
arm that ends free), `along arms N` (N on every arm; on a drooping arm from
its crest down, the arm running through them), `around stem N [from F]` (N
up the stem from the share F of its height; on an arch, along its back),
`at foot N` (N on the ground round the foot, beyond what the foot adds),
`under [N]` (hanging under every tip, and under what sits there, on a stalk
if what sits there reaches below the tip). Tiers take a range, `around stem
N [M]`, and the larger individuals have more; `at top [N [M]]` and `at tips
[N [M]]` stand a stack of tiers around a spike, `at foot` a skirt of tiers
round the foot. Any part may sit at any place on any skeleton, and a place
a skeleton lacks falls back to one it has: a plant without arms bears what
sits at tips on the tops of its stems, what sits along arms along its stems
and what hangs under the tips under the tops; a plant without a stem bears
what sits up the stem round its foot; wild limbs bear on their twigs. So any
mix of the lines of two records reads and draws: a record is written one
setting (or one part) to a line, every line readable on its own.

A record is refused, with its line and the reason, only for what cannot be
read (an unknown word, a number outside its range, a line said twice). A
plant whose picture would be more than 4 tiles wide or tall, or that would
bear more than 400 parts, is set to the largest there may be as it is read,
as the generator sets its own: its counts are lowered first, the largest of
them by one, again and again; then all its lengths by one factor, so that
its proportions stay. So a mix of two records is never refused for its size:
of 120 crossings of built-in species, line by line, every one reads and
draws, three of them set to the largest (of a thousand, every one reads and
draws as well). Nothing is refused for how it looks: closed rings, lone
pairs, bare skeletons, things that float and parts that hide each other are
all plants. A plant may not take the name of a built-in one, nor a name of
the generator (`generated-N`); a copy of such a record under its own name is
that record and adds nothing. `tilegen flora --print` writes the built-in
records with a note that explains every line, `--print NAME` one record in
its canonical form.

**The species built in**, and what each is made of (their notes say it in
words under the picture above):

| species | stem | arms | bears |
| --- | --- | --- | --- |
| `tree` | straight | none | a mass at top; fruit |
| `pine` | straight | none | tiers around stem (cone) |
| `bare tree` | straight | wild | nothing |
| `bush` | straight; a shrub | none | a mass at top, flat below; fruit |
| `parasol` | bow | a wheel of 6 to 8, rising | a mass at top, flat below |
| `weeper` | lean | a wheel of 5 to 7, drooping | a mass at tips |
| `fountain` | lean | a wheel of 4 to 5, drooping | a mass along arms |
| `spire` | straight | none | a mass at top |
| `cloud tree` | zigzag | 5 alternate, level | a mass at tips; a mass at top |
| `candelabra` | straight | 1 whorl of 4, square | a mass at tips; a mass at top |
| `bottle tree` | straight, a bottle | a wheel of 4 to 5, rising | a mass at top, flat below |
| `pagoda` | straight | none | plates around stem (cone, spaced) |
| `funnel` | wavy | none | plates around stem (funnel, spaced) |
| `corkscrew` | spiral (2 turns) | none | a mass at top |
| `arch` | arch | none | a mass around stem |
| `block tree` | straight | none | a square mass at top, flat below and above |
| `fork tree` | straight | a fork of 3 levels | a mass at tips |
| `cane` | 3 to 5 stems, straight, jointed | none | a mass at top |
| `wreath` | straight | none | a closed ring at top |
| `crescent` | straight | none | a ring open to a side at top |
| `antler` | zigzag | wild | a mass around stem, flat below |
| `spring` | spiral (5 turns) | none | nothing |
| `bare fork` | straight | a fork of 4 levels | nothing; fruit |
| `tangle` | wavy | 9 to 12 alternate, rising, order 0 | a mass at tips |
| `puffball` | straight | none | a mass at top |
| `barrel` | straight | none | a mass at top, flat below |
| `reed` | 7 to 9 stems, bow, jointed; a shrub | none | nothing |
| `sun wheel` | straight | a wheel of 16, level | nothing |
| `fan tree` | straight | a fork of 6 levels | a mass at tips |
| `bridge` | arch | none | plates around stem (cone) |
| `twin` | straight | a fork of 1 level | a mass at tips |
| `chandelier` | straight | 1 whorl of 4, square | tiers at tips (cone); tiers at top (cone) |
| `shelf tree` | straight | 4 alternate, level | plates along arms (cone) |
| `hoop tree` | straight | a fork of 2 levels | a closed ring at tips |
| `tent` | straight | a wheel of 10, running down | nothing |
| `star tree` | straight | none | a star at top |
| `tuft tree` | straight | wild | a mass at tips, in bloom |
| `club` | straight, a club | none | nothing |
| `totem` | straight | none | tiers around stem (column) |
| `hourglass` | straight | none | tiers around stem (hourglass) |
| `spindle` | straight | none | tiers around stem (lens) |
| `horseshoe` | straight | none | a ring open below at top |
| `dome` | 6 to 8 stems, arch | none | nothing |
| `mast` | straight | none | a diamond at top |
| `table tree` | straight | none | a square mass at top, flat below and above |
| `fishbone` | straight | 12 alternate, level | nothing |
| `helix` | spiral (3 turns) | none | a mass around stem |
| `carousel` | straight | a wheel of 6, running down | a mass at top, in bloom; a mass at tips, in bloom; plates around stem (cone, spaced) |
| `spider` | 5 stems, arch | none | a mass around stem |
| `lyre` | straight | none | a ring open above at top |
| `giant fungus` | waisted, round top, on a bulb; of flesh | none | an umbrella cap at top, red with white spots |
| `cap stack` | straight, thin | none | five disc caps around the stem, each smaller: a stack |
| `shelf tower` | ribbed (9), open top; of moss | none | seven shelves around the stem in a spiral |
| `plate tree` | straight | a fork of 2 levels, square arms | plates at tips |
| `lantern stalk` | bow; rings | a wheel of 6, drooping | glowing drops hanging under every tip |
| `organ tubes` | no stem | none | nine to twelve banded tubes at top |
| `crystal cluster` | no stem | none | a fan of crystal spikes at top; a ring of them at foot |
| `crystal tree` | square, a point; of crystal | none | spikes around the stem; a spike at top |
| `star stalk` | straight, thin | none | a burst of three-sided spikes at top |
| `bead column` | eight beads, round top; of moss; rings | none | nothing |
| `ribbed column` | ribbed (10), round top; of leaf; thorns | 1 whorl of 3, square, square arms | nothing |
| `pad chain` | pads (3 levels, forking); of leaf; spots | none | eggs at tips |
| `glow stump` | hollow, glowing inside; on fins | none | shelves around the stem, alternately |
| `stilt crown` | on eight stilts | none | a mass at top that floats over it |
| `ribbon` | flat, twisting two turns, wavy; violet with white veins | none | a pod at top |
| `seed orb` | straight, thin | none | an orb of 28 threads at top |
| `bulb bell` | bow, thin; on a bulb of moss | none | a bell at top |
| `drum tower` | five square drums, flat top; scales | none | a plate at top |
| `funnel cup` | a club, flat top; of leaf; ribs | none | a banded funnel cap at top; spindles of fruit at foot |
| `drifter` | round top, floating; of flesh, veined with glow | a wheel of 7, drooping | glowing balls at tips |
| `cap patch` | no stem, on a mound of moss | none | dome caps at foot; a glowing spindle floating at top |
| `thorn whip` | 4 stems, bow, thin; thorns | none | drops at top |
| `trumpet tree` | flared; streaks | 4 alternate, level | trumpets along arms |
| `cone hat` | jointed | a wheel of 3, level | a cone cap at top; bell caps at tips |

Between them they use every course, every way of branching and every way an
arm leaves the stem, every kind of part and every place (26 of the 60 pairs
of a kind and a place; the kit below shows all of them), every profile of
tiers, closed rings and rings open to the side, below and above, eleven
skeletons that bear nothing; every section, run of the girth, top, foot and
mark, every colour, plants without a stem and plants (and parts) that
float.

![The kit of plants: every kind of part at every place, the forms of the parts, every body, foot and mark, and every colour; at 32 pixels, at 16 shown twice as large, and from the side](docs/tiles/flora_parts.png)

**A biome grows species.** A biome record names its plants (here the
sample's biome, with four of its lines):

```
define biome strange
like temperate
note a wood of plants that are no known trees
grows coral 0.5
grows lantern 0.35
grows parasol 0.25
grows generated-8 0.3
end
```

`grows NAME [SHARE]` names a plant that is built in, made by a seed
(`generated-N`), or defined before the biome in the same text; `SHARE` (to
16) says how many times as much of it grows as its record says, and 0 takes
a plant out of what `like` brought. A biome without such a line grows the
four known kinds, as the nine built-in biomes do, and `plenty NAME ...`
works for a species as for any other kind of thing. A biome record carries
the records of the plants of one's own that it grows, so a registered biome
is complete in itself, and a map written out carries the plants it needs
(the built-in ones and those of seeds are known everywhere and are not
written). `--archetypes FILE` brings plants as it brings biomes, and a map
may define them among its lines (`define plant ... end`).

**A wood shows all its species.** A place of the map is a candidate for one
thing: the small things first (stones, grass, flowers), then the plants. In
a full stand, where the plants that may stand at a place want more of it
than the small things leave, each plant gets its part of what is left by
its part of what is wanted (its plenty, times its share), weighed by the
room it takes against the others there (a broad plant loses more of its
candidates to those in its way, so it gets more of them), and plants are of
one order, whatever their habit: where two want the same room, neither a
tree nor a shrub wins by being one. So a species named last, a broad one or
a shrub among trees stands about as often as its share says. Where the
plants want no more than is left, nothing changes. Twenty species that want
the same in one wood stand between 8 and 31 times each on the woods of
three seeds (16 to a species), named in either order, and one with a share
of three stands about three times as often: 41 times, where it stands 14
times with a share of one (`flora_stand`).

`docs/tiles/flora_sample.txt` holds three plants of one's own (`coral`,
like the fork tree and in pink bloom; `lantern`, a club of a stem with a
square crown on square arms; `diamond bush`) and the biome `strange`, which
grows them with eighteen of the built-in species (fourteen of them plants
that are no trees) and three from seeds. The woods in it:

![The woods in a biome that grows species of its own](docs/tiles/strange_woods.png)

**From a seed.** `generated-N` is the plant that the seed N makes: a biome
may say `grows generated-17`, and `tilegen flora --print generated-17`
writes its record, ready to edit and keep under a name of one's own. The
generator draws from everything the model can draw, at full range. There is
no table of which parts suit which skeleton: a habit, a course, a way of
branching, how the arms leave the stem, a section of the stem and of its
arms, a run of its girth, a top, a foot, a mark and a colour of its body are
each drawn alone (now and then no stem at all, or a plant that floats); then
none to three parts, each of any of the ten kinds at any of the six places,
in any form and any colour, with a mark of any kind or none, floating off
its place now and then; then every number of every setting over its whole
range, four times in five within its usual part, else anywhere in the range
or at one of its ends. A plant has a size of its own (the larger of the
width and the height of its largest individual: half a tile to nearly four
tiles, mostly one to two and a half; a shrub a third of a tile to two,
mostly a half to one), to which all its lengths are set by one factor, so
that the proportions drawn stay. The note says in words what came out ("a
zigzag square club-headed stem, on four stilts of crystal, three whorls of
five drooping arms, grown as a tangle, bare").

Nothing is drawn again for how it looks: not for being unlike a plant,
bare, busy, lopsided, a pair, a closed ring or hard to name. A record is
drawn again, from a fork of its seed, only if it is technically broken: a
picture with nothing in it, or one larger than the detail layer places (4
tiles), on tiles of 16, 24 or 32 pixels in one of the views. Over the seeds
1 to 400, one is drawn again (the first draw of the seed 271 had no stem,
no arms and nothing to bear but fruit, which then has nowhere to hang: an
empty picture); 26 have no stem, 39 float and 69 parts float off their
places, 52 bear nothing, 200 grow in strict order and 61 are tangles; every
value of every setting occurs (every section, run, top, foot and mark, every
colour of a body, a part and a mark, every kind of part at every place and
in every form), and of the 228 combinations of a body, a way of branching
and a first part the commonest comes 7 times.

![Plants from the seeds 1 to 40, with their notes](docs/tiles/flora_generated.png)

**Leanings.** The generator can be steered toward a theme by the leanings
of a world (`leanings.hpp`): six numbers from 0 to 1 (round, tall, heavy,
ornate, order, glow) and how strongly they pull. Every option of every
choice has a place on the axes it means something on (a cap or a pod is
round, a spike or a square section angular; whorls and perfect forks are
ordered, wild limbs wild; a thread is light and a bulb heavy; marks and many
parts are ornate; the glow role glows), and its weight is multiplied by
exp(4 pull (closeness - 0.5)); a number that means something on an axis (a
height on tall, a girth on heavy, a count of marks or parts on ornate) is
pushed toward the leaning by 0.8 pull of the way. No weight becomes 0 and
both ends of every range stay reachable, so a theme moves the odds and
never removes a form; at pull 0 the generator draws what it draws without
leanings, to the bit. The worlds round sets the leanings of a seed, so that
its plants, buildings and things belong together; `tilegen flora --generate
A-B --lean R T H O G P PULL` draws plants with leanings of one's own.

![Four themes: the species of eight seeds drawn with four sets of leanings far apart](docs/tiles/flora_themes.png)

![The woods in a generated biome: six species of one theme beside six without leanings](docs/tiles/theme_woods.png)

Its limits for now. Fronds, blades, hanging threads, fans and membranes
between arms are not made yet, and growth written as rewriting rules is not
either (both come next). The small growth (grass, flowers, mushrooms) is as
it was. The limbs of `arms wild` are grown on the grid of pixels, so such a
plant has other limbs, and a few more or fewer parts on them, on tiles of
another size. A body thinner than three pixels is painted as a stroke, so a
thin square or hollow stem shows as round on small tiles.

**`tilegen flora`** writes a sheet of every species known (built in, and of
the files given with `--archetypes`): eight individuals of each, top-down
and from the side, at 32 pixels and at 16 shown twice as large, in
temperate, autumn and the sample's amethyst (`flora_temperate.png` and so
on) or in `--biome NAME`; and a piece of the woods and of the village in a
biome that grows species of its own, at 32 and at 16 pixels
(`flora_places_strange.png`). `--generate A-B` writes a sheet of the plants
of the seeds A to B (`flora_generated_A-B.png`: three individuals each at 32
and at 16 pixels, with name and note) and lists them, with how many were
drawn again; with `--lean R T H O G P PULL` it draws them with those
leanings (`flora_lean_A-B.png`). `--parts` writes the kit: every kind of
part at every place on a plain stem, the forms of the parts, every body,
foot and mark, and every colour (`flora_parts.png`). `--print` writes the
built-in records with the note that explains every line, `--print NAME` one
record, and `--check FILE` reads a file and says what it holds (for each
plant whether every individual stands in one piece at every size, and what
of its structure does not show at 16 pixels, which is a measure and no
fault), or why it is refused. The sheets take about a quarter of a minute.

In C++ (`tiles/flora.hpp`), `PlantRecord` is a species; `builtin_plants()`
and `find_plant_record` give the built-in ones, `generate_plant(seed, lean)`
and `generated_plant(seed)` those of a seed; `plant_fault` says why a record
cannot be drawn, if it cannot, `plant_fit` sets one that is too large to the
largest (as the reader does), and `plant_broken` says whether its pictures
are empty or too large; `draw_plant(record, tint, seed, individual, view, tile,
dress)` draws one individual and says what it measures (its foot, its room,
how many limbs, masses, tiers and parts of the other kinds show, the pixels
of its body, its foot, each part and its marks, whether it floats);
`flora_of(tint)` is what a biome grows, and a `DetailSet` holds the
individuals of each of those species.

### Buildings

Ground is made of tiles that fit together at their corners. A building is
made the other way round: a map says where it stands, as a rectangle of
tiles, and the building is designed for that rectangle as a whole, then
drawn over the ground and cut into tiles when the map is baked.

The scale is that of the tiles, and close to the proportions of the towns of
16-bit role-playing games: a tile of 32 pixels is about a metre across, a
person would be a tile wide and one and a half high, a storey is two tiles of
front, a door is a tile wide and one and a half high, and a roof shows two
to four tiles. The rectangle holds all that is seen of a building from above
and in front, its roofs and below them its fronts; what a house leaves of it
is its garden, where the ground shows and the things of the detail layer
grow. Its shadow, the step before its door and the smoke of its chimney
reach a little beyond it.

**The view of what stands.** Everything that stands is seen from the south
and from above with its tops at a half ("flat tops, tall walls"): a height
and a width show as they are, a run straight back on the ground half as
long. So a tile of the rectangle of a building or an object holds a metre of
ground across and two metres back; the top of a box shows half as deep as
the box is, its front as tall; a level circle (the top of a tower, of a tank
or a barrel, a ring rail) is an ellipse twice as wide as it is deep, and the
bands and courses round a round thing are the front halves of such ellipses;
a wheel that stands facing the south is a circle. A point x across, y back
on the ground and z up shows at column x and row yf + (y - yf) / 2 - z,
where yf is the front edge of its rectangle: the view is anchored there, so
a footprint shrinks toward its front and the foot of a front on that edge
stands where the map has it. Everything that turns a point into a row of the
screen, or compares how near two points are, goes through that one view
(`Projection` in `solids.hpp`). Shadows fall as the poles cast theirs, 0.4 of
the height to the east and 0.2 of it to the south on the screen, in two
steps, and the tones of faces lie in the bands they were designed in (a
front a tone lighter than a face to the east). There is one view, without
exceptions: houses, halls, ramparts and modules, objects, lines and poles,
plants and the things of the detail layer all stand in it (see Lines and
Plants), so the stack of a hall, a pipe that runs into a boiler, the tower of
a rampart and a barrel before a house are solids of one kind, under one
light.

A wall that faces the front shows its face straight on, a wall that faces
east or west is not seen, and a roof shows its slopes as seen from above. A
ridge that runs along the front is a line across the screen; a gable that
faces the front stands straight on, with the ridge and the eaves running
from it straight up the screen. The roofs of towers are cones and pyramids
seen from above. The stack of a hall is a cylinder (see Objects and
machines): its top is an ellipse twice as wide as it is deep round its
mouth, its bands of stone and courses of brick are the front halves of such
ellipses, as the edge of its crown is, its foot follows the slope of the
roof it stands on, and its shade falls on the roof by the light that casts
every other shadow.

![A town at the scale of its houses](docs/tiles/town.png)

A map lists its buildings after its keys:

```
building house 1 1 6 7
building house 8 0 7 8 plan ell adds 2 wall stone roof slate shape facing
building house 16 1 7 7 plan you storeys 2
```

that is the kind, the top left tile, the width and the height in tiles, then
any of the kind's choices and `seed`. What a map leaves out, the seed
chooses. Buildings may not stand on the same tiles.

| kind | tiles | choices |
| --- | --- | --- |
| `house` | 3 to 12 wide, 4 to 10 high | `plan` (`block`, `ell`, `tee`, `you`, `tower`: see below), `adds` (`0` to `3`: how many more parts), `storeys` (`1`, `2`: of the main block), `wall` (`timber`, `stone`, `brick`, `boards`) and `roof` (`shakes`, `slate`, `pantiles`, `thatch`), those of the main block (other parts may differ), `shape` (of the main roof: `gable`, its ridge along the front; `hip`; `facing`, its gable to the front), `paint` (of shutters and doors: `green`, `blue`, `red`, `ochre`), `smoke` (`no`, `yes`) |
| `rampart` | 12 to 64 wide, 14 to 64 high | a town wall round a court, with a tower at each corner, towers on long walls and a gatehouse in the south wall (see below): `wall` (`stone`, `brick`), `roof` (of the towers: `battlements`, `slate`), `shape` (of the towers: `square`, `round`), `storeys` (`1`: walls three metres high, `2`: four), `paint` (of the banners) |
| `hall` | 5 to 16 wide, 5 to 12 high | a hall of the machine age with tall arched windows and a round stack of brick, and as the seed and the room say an office, a lean-to, an entrance block or a loading canopy (see below): `wall` (`brick`, `iron`), `roof` (`tin`, `copper`, `slate`), `shape` (of the main roof: `gable`, its ridge along the front; `lantern`, a gable with a monitor of louvres along its ridge; `sawtooth`, teeth of north lights; `facing`, its gable to the front), `storeys` (`1`, `2`), `paint` (of the door), `smoke` (`no`, `yes`: from the stack) |
| `module` | 3 to 12 wide, 4 to 10 high | a module of a station, and as the seed and the room say a lower wing, an airlock, a dome or a mast (see below): `wall` (`plating`, `housing`: darker), `shape` (of its roof: `vents`, `solar`), `storeys` (`1`, `2`), `paint` (its lights: `cyan`, `amber`, `green`, `red`) |

#### Houses

Houses are seen in the view of what stands (above): the top of a block
shows half as deep as the block is, its walls stand at their full height,
and a round tower stands on an ellipse twice as wide as it is deep. Houses
are laid out in metres, by constants that can be retuned together: the
walls of a storey are 2 metres high (of two, 3.7), roofs rise 0.9 of their
run and the roofs of towers 1.75, the eaves reach an eighth of a metre past
the walls, a main block is 2.5 to 4.5 metres deep (4 of two storeys), wings
stand 2 to 4.5 metres out before it.

A house is a few volumes on a plan. A small grammar grows the plan from the
seed and the rectangle: a main block of one or two storeys, and as the plan
and the room allow,

* wings toward the street: one at an end (`ell`), one in the middle with its
  gable to the street (`tee`), or one at each end with a court between them
  (`you`);
* or a tower at a front corner (`tower`), round under a cone or square under
  a pyramid, rising a storey or so above the main eaves, its point above the
  main ridge;
* and up to three more parts (`adds`): a wing behind, whose gable runs back
  and shows well above the main roof (seven eighths of a tile at the least,
  so that it reads as a wing and not as a small peak over the main ridge:
  where it would not, the grammar leaves it out and takes another part); an
  annex on a side (a pair of them,
  mirrored, on a `tee` or a `you`), under a lean-to where one fits below the
  main eaves, else under a gable of its own; a porch at the door, a small
  gable on two posts; a turret at a front corner.

Each volume has its own storeys, roof and materials, and its front the dress
of its wall and its seed (see below): stone its quoins, lintels or arches
and a string course, brick a soldier course or an arch and now and then
quoins, timber and boards a plinth, boards heads of timber; the door a hood,
a canopy or neither, one step or two; the roof gutters or none, dormers or
none, caps of tiles or lead; so neighbouring houses differ more. A wing may
be lower than the main block and an annex is; a wing may be of stone on a
house of timber or of boards, an annex of boards, under shakes, a tower of
stone or brick under slate. A wing's ridge stays under the main ridge and
runs into its slope. The rules of the grammar are rules of room: what rises
above the main block's back (its roof, a wing behind, the point of a tower)
and what stands before its front (wings, a tower, a porch) share the height
of the rectangle with the depth of the main block; a gable to the front
rises with the width of its block, so it is no wider than the height allows;
every volume stays inside the rectangle on the screen (its ridges, its
chimney and the point of its tower too), and its shadow within the reach (a
tall house keeps a little away from the east edge). What is left is garden:
beside the wings, behind the house where its roofs are low, above a block
that does not fill its rectangle.

![Houses of every plan](docs/tiles/houses.png)

The door is in the front of the main block (in its middle where that shows
whole, else in the middle of what a wing or a tower leaves of it) or of a
wing (a `tee`'s, and now and then an `ell`'s), on the street side, with
nothing between it and the street, and a step of stone before it. A `tee` or
a `you` is its own mirror image: its wings, annexes and fronts come in
mirrored pairs, and its porch, wing behind and chimney stand on its axis. An
`ell`, an annex at one side or a tower make a house that is not, as they
should.

The volumes are solids (see Objects and machines), drawn in the view of
what stands: walls whose tops follow their roofs, and roofs made of planes, each of which
knows where a point lies on it, along its eaves and up the slope from them.
A roof whose ridge runs along the front and a hip are prisms; a gable that
faces the front and a lean-to are slabs, so that the gable's triangle of
wall shows under them; a tower's roof is a cone or a pyramid. Where two roofs
meet, the nearer surface is drawn, so the valleys where a lower roof runs
into a higher one, and the hips where the slopes of one roof meet, come from
the geometry, without being drawn. The eaves reach a little past the walls
and show their boards, a gable to the front its barge boards. A chimney is a
box of brick under a cap of stone, on the main ridge or at a gable end, its
flue a slot in its cap (never a dot). A large house that is not its own
mirror image (a main block 5 metres wide, or 4 of two storeys, or one with a
wing behind) now and then has a second chimney, at the back of its wing
behind or toward the other end of the main ridge, never over the first on
the screen and never its mirror image (two chimneys at the two ends of a
block would stand as a pair).

A front faces the south, so it is drawn straight on: a frame of timber
filled with plaster (posts, rails and braces), stone in courses, brick in its
bond, or boards, over a plinth of stone; windows with their frames and bars,
shutters and boxes of flowers, and the door, drawn flat in the skin of the
wall. It has depth: its windows and its door are set into the wall, so the
wall's thickness shows in a reveal along the top of each hole and down its
west side, in shade, the frame standing back in the rest of it; over each
window is a head in the wall's own stuff (a lintel or an arch of stone, a
soldier course or an arch of brick, a head of timber on boards; the rails of
a timber frame are its heads); stone has quoins at its corners, and some
brick quoins of stone. What stands out of the wall is a solid of its own, in
the view of what stands, so it shows lower by half as far as it stands out,
and is placed so that it still sits where it belongs: a sill under every
window, of stone on stone and brick, of timber on timber and boards, its top
at the foot of the hole; a string course at the floor of the upper storey of
stone and brick; a plinth of stone under timber and boards, broken by the
door; one step before the door or two, of stone, or of timber on a timber
house; over the door of a house without a porch, now and then a hood on two
brackets or a small canopy, raised as far as standing out brings it down, so
that it shows over the head of the door.

**The light of the fronts.** A front faces the south, away from the light of
the view, which comes from the north-west behind the houses; it keeps the
tone of its band, a tone lighter than a wall to the east, as everything was
designed. What stands out of a front throws its shade on it by the light of
the view mirrored in the plane of the front (`front_light` in `solids.hpp`):
from the south-west and above, as steep as the light comes down on the ground
and leaning as far to the east. So a thing that stands out s throws its
shadow 2.5 s down the front and s to the east, and as it shows s / 2 lower
itself, 2 s rows of the shadow show below it: under a sill a row or two,
under a hood more, a band under the eaves (twice as many rows as the eaves
reach out) that follows the barge boards down a gable, a strip beside a
downpipe, the shade of a porch's roof on the door behind it. It is cast ray
by ray, as every shadow is, in two steps: three tones in its core (a front is
busy with courses and joints), one along its far side. The tops of what
stands out (a sill, a step, a hood) take the same light, not the view's, in
whose shadow they would all lie.

The roofs are of wooden shakes, slate, clay pantiles
or thatch, their courses laid on each slope along its eaves: on a slope that
faces the south a course is a row of the screen, on one that faces east or
west a column, on a cone a level ring (the front half of an ellipse on the
screen); the courses of a roof's slopes lie at the same heights, so they
meet in its hips. In each course the butt catches the light and the course
above shades its top. Each slope takes its tone from the light: those that
face the west and the north lit, those that face the east in shade, and one
part shades another where it stands between it and the light (a tower, a
chimney, a dormer, a higher volume: their shadows fall down the slopes below
them). A slope that faces the north is steeper than the view and is not
seen. On tiles of 16 a course on a slope that faces east or west would be a
column two or three pixels wide, which reads as stripes: there every other
course of the south slope's is laid (four columns or more), and they still
meet in the hips.

Roofs are not plain. Along every ridge and hip runs a cap, a round solid
whose top is the ridge, so that it stands proud of the slopes and the outline
of the roof is what it was (capping tiles of the roofing's clay or wood, a
roll of lead on some slate, a ridge of straw on thatch); a lean-to has none,
a cone its point. Where one roof runs into another (a valley), where a
roof meets the foot of a chimney or the front of a dormer, or runs against
the walls of another volume, there is lead: two pixels side by side, of two
such parts, whose points lie within a little over two pixels of each other
are where they meet, so the flashing follows every valley the geometry makes.
Gutters hang under the eaves of the south slopes (not of thatch, which drips
from its eaves), and downpipes run from the main gutter down the corners of
the main front that show (on a house that is its own mirror image, both or
neither). Large roofs carry dormers on their south slope, by a rule: in a
row about the axis of the main front (of the house, on one that is its own
mirror image), a metre and a half apart, one on the axis, or three, four or
five, never a pair alone; each a small volume whose front stands on the
slope under a gable of its own that runs back into the roof (its valleys
leaded), with a window set into it and a sill, its ridge a quarter of a metre
under the main ridge, within the slope (inside its hips) and clear of the
roofs of wings and towers; boarded on a house of timber or boards. Its
window is lit at dusk by the rule of the fronts.

The shadow of a house falls as the objects' and the poles' do, 0.4 of the
height to the east and 0.2 of it to the south on the screen, in two steps:
the light of the view of what stands is set so that it does (on the ground
of a house, which shows at a half, it falls 0.4 of the height to the south).

Each front has a place for a window on every tile of it, laid about its
middle, or about the door (an odd number then, the door in the middle one).
Which places have one is a row of a one-dimensional automaton that treats
its left and its right neighbour alike (rule 90 or 150), run for a few steps
from a start that is its own mirror image: every front is symmetric about
its middle or its door, and no two in a street are alike. The ground floor
of the main block shows where nothing stands before it, its upper floor also
above whatever is lower than its sills, its windows over those below. The
braces of a timber frame are set by the same rule. Buildings age with the
map (`weather`): moss gathers where the damp stays (low on the slopes, on
the slopes in shade), shingles fall, plaster comes away from the wattle. In
frost their roofs are under snow, and what faces up (a sill, a step, a hood,
a cap, a gutter) too, with icicles at the eaves; at dusk (the biome
`twilight`) their windows are lit, never as a pair: in no row of windows (a
row of dormers too) are two lit alone that are mirror images about the door
or the middle of their front (a third is lit, or one put out). Smoke rises
from the chimneys of some houses and the stacks of halls, in the loop of
eight frames; the lights of modules run along a band under their roofs, and
their beacons blink.

What a map asks of a house must fit its rectangle: a plan, two storeys, a
gable to the front, more parts. A house that asks for what does not fit is
refused, and the message names the width or the height it needs (a `you` 5
tiles wide needs 6; a gable to the front on a house 7 tiles wide, one
storey, 5 tiles of height); what the map leaves to the seed, the seed
chooses so that it fits: a house without room for two storeys of the plan it
asks for has one. `building_parts` names the parts of a building besides its
main volume (of a house its wings, annexes, porch, tower or turrets), and the
JSON of a baked map lists them.

![The town at dusk](docs/tiles/town_dusk.png)

The town has three rows of houses on rectangles of 5 to 8 tiles wide and 5
to 7 deep (36 x 25 tiles in all), with streets of cobbles before them, a
street from the north crossing them, a square of mosaic, and a canal with a
quay along its east side; pickets run across the gaps between the houses of
a row, along their fronts.

#### Halls

A hall of a works is built as a house is: a few volumes on a plan in metres,
grown from the seed and the rectangle by a small grammar and drawn as solids
in the view of what stands, each front drawn flat in the skin of its wall,
what stands out of it a solid of its own. The main hall has walls three
metres high (four of two storeys) under a roof of one of four shapes
(`shape`): a gable whose ridge runs along the front; a lantern, that gable
with a monitor along its ridge, a box of louvres under a gable of its own
that stops a metre short of the ends; a sawtooth, a row of teeth whose
glazing faces the north and is not seen from the south, so that what shows
is the slope of each tooth and a roll of lead along its ridge; or a gable to
the street. It is as deep as the seed's share of the room allows, found an
eighth of a metre at a time so that everything stays inside the rectangle on
the screen and every shadow inside the reach. As the seed and the room say,
up to three additions stand with it:

* an office at one end, of brick whatever the hall, lower than the hall,
  under a steeper gable of slate or of the hall's roofing, with sash windows
  on one floor or two and a string course between them;
* a lean-to along a side, of corrugated sheet under tin, with one window;
* an entrance block before the middle of the front, its gable to the street,
  the door in it and a half-round window in its gable (the main front stands
  back behind it);
* or, where there is no entrance block, a loading canopy over the door on
  iron brackets.

The stack is a round chimney of brick banded with stone (see Buildings,
above): on the main ridge, near the back of a gable to the street, or on the
back tooth of a sawtooth; it rises a metre and three quarters above the
ridge (a metre where there is no room for more), its crown at the most a
tile and a quarter above the rectangle, and smoke rises from it if the map
says so (`smoke`), in the loop of eight frames, inside the picture.

A front is laid out as a house's: bays a metre apart about the door, whose
bay is two metres wide, which have tall arched windows of small panes in
iron frames and which louvred vents, by a row of rule 90 or 150 from a start
that is its own mirror image, so that every front is its own mirror image
about the door or its middle. The walls are of brick in its bond or of
riveted plates of iron (`wall`) on a plinth, with pilasters between the bays
and at the ends and a cornice under the eaves, which stand out of the wall;
every window is set into the wall, its reveal along its top and its west
side, over a sill, and the door stands back under a lintel of iron. The
roofs are of corrugated tin, of copper in standing seams or of slate in
courses (`roof`); caps run along their ridges, gutters hang under their
eaves with downpipes of copper down the corners of the main front, and there
is lead where roofs meet each other or the stack. Tin rusts with the years,
copper turns brown and then green, moss gathers on slate; in frost the roofs
and what faces up are under snow. At dusk the windows are lit by the rule of
the fronts: never two alone that are mirror images about the door or the
middle of their front.

A hall that asks for what does not fit is refused, and the message names the
height it needs for its roof and its stack (a hall 5 x 5 of two storeys
needs 6 tiles of height; one 6 x 5 of two storeys with a gable to the
street, 8), or else the width; what the map leaves to the seed, the seed
chooses so that it fits. `building_parts` names its additions (`office`,
`lean-to`, `entrance`, `canopy`).

#### Ramparts

A rampart is built of volumes on a plan in metres too: walls two metres thick
round a court, three metres high (four of two storeys), each with a walk of
flagstones on top, which shows a tile deep, and merlons along its outer
edge; a tower at each corner, square under a pyramid of slate, round under a
cone, or open with battlements round its platform (`shape`, `roof`); towers
between them on walls longer than nine metres, more often than not of
another make than those at the corners; and in the middle of the south wall
a gatehouse that stands out before it: a block with the gateway under an
arch through it (voussoirs round the arch, the portcullis drawn up into it,
and two banners in the paint of the rampart, mirror images of each other
about the gate), with battlements or a hipped roof of slate on top; or a
lower block between two round towers. The south wall stands half a metre
behind the front edge of the rectangle, so that its towers and its
gatehouse stand out before it; the north wall stands as far up as lets the
towers behind stand inside the picture (their tops at the most a tile and a
half above the rectangle); the corner towers stand in from the corners as
far as keeps their shadows inside the reach. A rampart is its own mirror
image about its gate, the battlements of every tower too.

Seen from the south and above, the north wall shows its walk and the face it
turns to the court, its merlons along its far edge; the side walls show
their walks; the south wall its walk and its outer face with the gate. The
court between them is the map's: its ground shows, and houses may stand in
it. The far side (the north wall, the side walls and their towers) is drawn
behind everything that stands in the court, the near side (the south wall,
its towers and the gatehouse) in its turn. The faces are of dressed stone in
courses of blocks or of brick (`wall`); a string course of stone runs under
the walks and round the towers, a batter stands out at the foot of the outer
face, square towers of brick have quoins of stone, and towers have arrow
slits on their axes. The damp greens the feet of the faces with the years,
and old walls have lost merlons, as many and as placed either side of the
gate.

A rampart whose court would show less than three tiles is refused, and the
message names the height it needs (one 12 x 14 of two storeys with roofs of
slate on its towers needs 16). `building_parts` names its gatehouse
(`gatehouse`, or `gatehouse with towers`) and a `wall tower` for each tower
between its corners.

![A walled town: a rampart with towers and a gatehouse, a moat, houses in the court](docs/tiles/walled.png)

#### Modules

A module of a station is a few volumes too: a main module under a flat roof
with a rim, two metres high (three of two storeys) and two to eight metres
deep, and, as the seed and the room say, up to three additions: a lower wing
at one end, an airlock before the door (the main front stands back behind
it), a dome of glass on the axis of the roof, a mast with a beacon at one
end of it. On the roof,
among them, are vents and a hatch, or panels of solar cells tilted to the
south (`shape`). Every surface has the seams of its plating laid on it,
panels a metre square on the walls and the roofs (`wall`: `housing` is
darker); a skirt runs along the foot, pillars stand out at the corners, and
a band of lights runs under the rim of the main module, its light running
along it in the loop of eight frames. The door slides, set back in a lit
frame over a sill of hazard stripes. A front has places for windows a metre
apart about the door or its middle, which have them by a row of rule 90 or
150, so that it is its own mirror image (a main front with room for windows
has some); or its windows are one band from end to end (on a wing, or above
the door of a main front of two storeys, which has one where it would have
no windows). The windows are set into the plating with a reveal; by day
their glass is dark, at dusk they are lit in the light of the module's
paint (`paint`), never two alone that are mirror images about the door or
the middle of their front (one of them is put out).

A module that asks for more height than it has is refused, and the message
names the height it needs (one 4 tiles high of two storeys needs 5).
`building_parts` names its additions (`wing`, `airlock`, `dome`, `mast`).

#### Buildings on a map

A baked map with buildings has a layer `standing` after its ground and its
lines: the buildings, with the objects among them (see Objects and machines),
cut into tiles, every different tile once, with eight frames where smoke
moves. The JSON lists every building with its choices and its parts, the
tiles it stands on (`ground`; a rampart the ring of its walls) and where its
door and windows are (`openings`, in pixels of the map, the door first), so
that a game can put the way in at the door. The things of the detail layer
keep clear of every pixel a building draws (its smoke aside), so that the
garden of a house and the court of a rampart take things. In C++,
`draw_buildings` draws the buildings of a map over a transparent picture,
`draw_standing` the buildings and the objects together, `building_openings`
says where a door is, `building_parts` what a building is made of, and
`render_map` draws a whole map (ground, what stands and things) without
baking it; `house_details` says where the details of a house show (its door,
a window, a dormer, a chimney, its ridge, a valley, its gutter). `tilegen
buildings` writes the town in every palette and at three ages, its smoke in
motion, every wall and roofing of a block in each shape of its main roof,
contact sheets of houses over many seeds and every plan at 32 and at 16
pixels, a sheet of the details of houses close at 32 and at 16 pixels
(`house_details.png`), a sheet of the roofs and where they meet, the walled
town, the halls, modules and ramparts in their choices (`halls.png`,
`modules.png`, `ramparts.png`), contact sheets of each over many seeds at 32
and at 16 pixels (`halls_contact_32.png` and the others), and the halls,
modules and ramparts as they were drawn before they were built for the view
of what stands beside how they are drawn now
(`buildings_before_after.png`).

#### Architectures

How the buildings of a town are proportioned is a record in text, an
*architecture*: the pitch of the roofs, the height of the storeys, how far
the eaves reach, how large the windows are and how far apart they stand, how
deep and how wide a house may be, what its wings, towers, chimneys and
dormers measure, how often it takes each kind of addition and each piece of
dress, and what the seed of a house leans toward (plans, roof shapes,
roofings, walls); and the same for the halls of a works, the walls of a town
and the modules of a station. A map names an architecture, a seed can write
one, and a town built in another architecture is another town: the same lots
and the same seeds give other houses. The numbers that the sections above
give for houses, halls, ramparts and modules are those of the architecture
`classic`, which is what a map gets that names none: with it every building
is drawn as it was before architectures were records, to the pixel.

![One street in every built-in architecture](docs/tiles/architectures.png)

```
define architecture steep thatch example
note low stone walls under steep thatch that comes far down; small deep-set windows; stout round towers
like classic
house pitch 1.4 eaves 0.25
house storey 1.8 upper 1.5
house window 0.4 0.55
house bay 1.25
tower pitch 2.2 rise 1.5 round 0.8
weight roof shakes 0.1 slate 0.1 pantiles 0 thatch 0.8
weight wall timber 0.2 stone 0.6 brick 0 boards 0.2
weight shape gable 0.5 hip 0.1 facing 0.4
end
```

A record stands between `define architecture NAME` and `end`, in a file of
records (`--archetypes FILE`, beside biomes and archetypes of one's own) or
in a map. A name is small letters, digits, `-` and `_`, with single spaces
between its words; it may not be the name of a built-in architecture, nor
start with `generated`, which is the generator's. A record starts as the
classic architecture, or as a copy of the one that `like NAME` names (a
built-in one, `generated-N`, or one defined before it; `like` comes before
every line that says a number), and its lines say what it changes. `note
TEXT` is a line about it. A line of numbers is the word of its group and
then keys with their numbers; a group may have several lines, and a key is
said once. Lengths are in metres (a tile is a metre across, and a metre up
is a tile's height on the screen), a pitch is the rise of a roof over its
run, and `often` and the other shares go from 0 to 1. Every number has a
range, and a number outside it is refused with its line and the range:

| line | key | from | to | classic | what it is |
| --- | --- | --- | --- | --- | --- |
| `house` | `pitch` | 0.1 | 3 | 0.9 | the pitch of a house's roofs |
| `house` | `eaves` | 0 | 1 | 0.125 | the reach of the eaves beyond the walls |
| `house` | `thick` | 0.0625 | 0.375 | 0.09375 | the thickness of a roof |
| `house` | `storey` | 1.5 | 4 | 2 | the height of the ground floor |
| `house` | `upper` | 1.25 | 3.5 | 1.6875 | the height of the upper floor |
| `house` | `plinth` | 0 | 0.75 | 0.25 | the height of the plinth |
| `house` | `window` W H | 0.1875, 0.25 | 2, 3 | 0.55 0.75 | a window of the ground floor |
| `house` | `sill` | 0.125 | 2.5 | 0.6875 | the height of the sills of the ground floor above the ground |
| `house` | `door` W H | 0.5, 1 | 2, 3 | 0.875 1.5 | a door |
| `house` | `bay` | 0.5 | 3 | 1 | the spacing of the places for windows |
| `house` | `clear` | 0.25 | 1.5 | 0.5 | the wall a place for a window needs either side of its middle |
| `house` | `full` | 0 | 1 | 0 | how often a place for a window that the seed's rule leaves blank has one all the same |
| `house` | `pairs` | 0 | 1 | 0 | how often a house lets two dormers, two chimneys or two lit windows stand alone as a pair |
| `upper` | `window` W H | 0.1875, 0.25 | 2, 3 | 0.55 0.6875 | a window of the upper floor |
| `upper` | `sill` | 0.125 | 2 | 0.4375 | the height of the sills of the upper floor above its floor |
| `main` | `width` | 1.5 | 6 | 2.5 | the least width of the main block |
| `main` | `garden` | 0 | 8 | 1 | the most of the room across that the main block may leave as garden |
| `main` | `least` | 1 | 5 | 2.5 | the least depth of the main block |
| `main` | `most` | 1 | 8 | 4.5 | the most depth of a main block of one storey |
| `main` | `two` | 1 | 8 | 4 | the most depth of a main block of two storeys |
| `wing` | `width` | 1 | 4 | 1.75 | the least width of a wing toward the street |
| `wing` | `wider` | 0 | 3 | 1.25 | how much wider a wing may be |
| `wing` | `out` | 0.5 | 4 | 2 | how far wings stand out at the least |
| `wing` | `more` | 0 | 5 | 2.5 | how much further wings may stand out |
| `wing` | `door` | 0 | 1 | 0.35 | how often the door of an L is on its wing |
| `wing` | `lower` | 0 | 1 | 0.4 | how often the wings of a house of two storeys have one |
| `behind` | `width` | 1 | 4 | 1.75 | the width of a wing behind |
| `behind` | `wider` | 0 | 3 | 1 | how much wider a wing behind may be |
| `behind` | `back` | 0.5 | 4 | 1.5 | how far a wing behind reaches back at the least |
| `behind` | `more` | 0 | 4 | 1.5 | how much further a wing behind may reach back |
| `behind` | `far` | 2 | 10 | 5 | how far a lower wing behind may have to reach to show |
| `behind` | `lower` | 0 | 1 | 0.6 | how often the wing behind a house of two storeys has one |
| `behind` | `often` | 0 | 1 | 1 | how often a house would take a wing behind before its other additions (0: never) |
| `annex` | `width` | 0.75 | 3 | 1.25 | the width of an annex |
| `annex` | `wider` | 0 | 2 | 0.5 | how much wider an annex may be |
| `annex` | `depth` | 1 | 5 | 2.5 | the least depth of an annex |
| `annex` | `back` | 0 | 2 | 0.5 | how far an annex may stand back from the front |
| `annex` | `lean` | 0 | 1 | 0.75 | how often an annex is a lean-to where one fits |
| `annex` | `often` | 0 | 1 | 1 | how often a house would take an annex before its other additions (0: never) |
| `porch` | `width` | 0.75 | 3 | 1.25 | the width of a porch |
| `porch` | `out` | 0.5 | 3 | 1.5 | how far a porch stands out |
| `porch` | `often` | 0 | 1 | 1 | how often a house would take a porch before its other additions (0: never) |
| `tower` | `pitch` | 0.25 | 6 | 1.75 | the pitch of the cone or pyramid of a tower |
| `tower` | `radius` | 0.5 | 2 | 0.75 | the least radius of a tower |
| `tower` | `wider` | 0 | 1 | 0.25 | how much wider the radius of a tower may be |
| `tower` | `rise` | 0 | 5 | 1.25 | how far the walls of a tower rise above the main block's |
| `tower` | `more` | 0 | 3 | 0.5 | how much further a tower may rise |
| `tower` | `round` | 0 | 1 | 0.6 | how often a tower or a turret is round |
| `tower` | `slit` W H | 0.125, 0.25 | 0.5, 2 | 0.25 0.8125 | a slit of a tower |
| `tower` | `sill` | 0.25 | 2 | 0.75 | the height of the lower slit above the ground |
| `turret` | `radius` | 0.3125 | 1 | 0.5 | the least radius of a turret |
| `turret` | `wider` | 0 | 0.5 | 0.125 | how much wider the radius of a turret may be |
| `turret` | `rise` | 0 | 3 | 0.75 | how far the walls of a turret rise above the main block's |
| `turret` | `more` | 0 | 2 | 0.5 | how much further a turret may rise |
| `turret` | `often` | 0 | 1 | 1 | how often a house would take a turret before its other additions (0: never) |
| `chimney` | `size` W D | 0.1875, 0.25 | 1.25, 1.25 | 0.375 0.5 | a chimney |
| `chimney` | `rise` | 0.125 | 3 | 0.4375 | how far a chimney rises above the ridge |
| `chimney` | `most` | 1 | 6 | 2 | the most chimneys of a house (a whole number) |
| `chimney` | `second` | 0 | 1 | 0.7 | how often a large house has a second chimney |
| `chimney` | `smoke` | 0 | 1 | 0.65 | how often smoke rises from a chimney |
| `dormer` | `size` W H | 0.375, 0.25 | 1.5, 1.25 | 0.625 0.5 | the front of a dormer |
| `dormer` | `gap` | 0.75 | 4 | 1.5 | how far apart dormers stand |
| `dormer` | `most` | 1 | 12 | 5 | the most dormers in a row (a whole number) |
| `dormer` | `often` | 0 | 1 | 0.7 | how often a roof with room for dormers has them |
| `dress` | `quoins` | 0 | 1 | 1 | how often a front of stone has quoins |
| `dress` | `brick-quoins` | 0 | 1 | 0.45 | how often a front of brick has quoins of stone |
| `dress` | `courses` | 0 | 1 | 1 | how often a front of stone or brick of two storeys has a string course |
| `dress` | `plinths` | 0 | 1 | 1 | how often a front of timber or boards has a plinth of stone |
| `dress` | `sills` | 0 | 1 | 1 | how often the windows of a house have sills |
| `dress` | `shutters` | 0 | 1 | 0.6 | how often a front has shutters |
| `dress` | `boxes` | 0 | 1 | 0.5 | how often a front has boxes of flowers |
| `parts` | `wing-stone` | 0 | 1 | 0.25 | how often a wing of a house of timber or boards is of stone |
| `parts` | `annex-boards` | 0 | 1 | 0.45 | how often an annex is of boards |
| `parts` | `annex-shakes` | 0 | 1 | 0.4 | how often an annex is under shakes |
| `parts` | `tower-stone` | 0 | 1 | 0.7 | how often a tower of a house of timber or boards is of stone, not of brick |
| `parts` | `tower-slate` | 0 | 1 | 0.6 | how often a tower is under slate |
| `hall` | `pitch` | 0.2 | 2 | 0.5 | the pitch of the main roof of a hall |
| `hall` | `tooth` | 0.4 | 2 | 0.8 | the pitch of a tooth of a sawtooth roof |
| `hall` | `office` | 0.2 | 2 | 0.8 | the pitch of the roof of an office |
| `hall` | `lean` | 0.2 | 1 | 0.45 | the pitch of a lean-to of a hall |
| `hall` | `entrance` | 0.3 | 2 | 0.75 | the pitch of the gable of an entrance block |
| `hall` | `storey` | 2.5 | 5 | 3 | the height of the walls of a hall |
| `hall` | `tall` | 3 | 6 | 4 | the height of the walls of a tall hall |
| `hall` | `bay` | 0.75 | 2 | 1 | the spacing of the bays of a hall |
| `hall` | `arch` | 0.375 | 1.5 | 0.6875 | the width of an arched window of a hall |
| `hall` | `sill` | 0.25 | 1.5 | 0.5625 | the height of the sills of a hall's windows above the ground |
| `hall` | `head` | 0.25 | 1.5 | 0.5625 | how far the heads of a hall's windows stay under the top of its walls |
| `hall` | `door` W H | 1, 1.5 | 3, 3.5 | 1.5 2.1875 | the door of a hall |
| `rampart` | `thick` | 1 | 2 | 2 | the thickness of a town wall |
| `rampart` | `height` | 1.5 | 4.5 | 3 | the height of a town wall |
| `rampart` | `tall` | 2 | 4.5 | 4 | the height of a tall town wall |
| `rampart` | `merlon` W H | 0.125, 0.125 | 0.75, 0.75 | 0.25 0.3125 | a merlon |
| `rampart` | `step` | 0.25 | 1.5 | 0.5 | from one merlon to the next |
| `rampart` | `tower` | 1 | 2.5 | 1.375 | half the width of a corner tower |
| `rampart` | `rise` | 0.5 | 3 | 1.25 | how far a corner tower rises above the walls |
| `rampart` | `pitch` | 0.25 | 6 | 1.75 | the pitch of the roofs of its towers |
| `rampart` | `gate` W H | 1, 1.5 | 3, 3.5 | 1.5 2.125 | the gateway |
| `rampart` | `above` | 0.5 | 3 | 1.25 | how far the gatehouse rises above the walls |
| `module` | `storey` | 1.75 | 3.5 | 2 | the height of the walls of a module |
| `module` | `tall` | 2.5 | 5 | 3 | the height of the walls of a tall module |

A `weight` line says what the seed of a house leans toward, as a list of
names with their weights: `weight roof shakes 0.1 thatch 0.9`. A line says
the whole list: a name it leaves out weighs 0, one at least is above 0, none
is above 100, and they need not add up to 1.

| list | names | classic |
| --- | --- | --- |
| `storeys` | `one`, `two` (two only where the rectangle is high enough) | 0.5, 0.5 |
| `plan` | `block`, `ell`, `tee`, `you`, `tower` | 0.2, 0.3, 0.15, 0.15, 0.2 |
| `shape` | `gable` (along the street), `hip`, `facing` (its gable to the street) | 0.4, 0.3, 0.3 |
| `roof` | `shakes`, `slate`, `pantiles`, `thatch` | 0.3, 0.25, 0.3, 0.15 |
| `wall` | `timber`, `stone`, `brick`, `boards` | 0.25 each |
| `adds` | `none`, `one`, `two`, `three`: how many additions | 0.2, 0.4, 0.3, 0.1 |
| `front` | `mirrored` (a front that is its own mirror image about its door), `aside` (the door a few bays to one side, where the front has the bays for it) | 1, 0 |
| `door` | `plain`, `hood`, `canopy`: what is over the door | 0.34, 0.34, 0.32 |
| `stone-head` | `lintel`, `arch`: over the windows of stone | 0.5, 0.5 |
| `brick-head` | `soldiers`, `arch`, `lintel`: over the windows of brick | 0.45, 0.35, 0.2 |

What cannot be built is refused when the record is read, with the line that
says it and the reason. A door needs a quarter of wall above it under its
storey, and so does the head of a window; half of the door shows under the
eaves (seen from above, eaves hide the top of the front under them: half a
metre and the pitch for each metre they reach out); a window is a quarter
narrower than its bay and has an eighth of clear wall beside it; the sills
lie above the plinth; a slit fits its tower and a turret; a wing holds the
door, and a porch is wider than it; the least depth of the main block is no
more than its most, and no less than a chimney is deep; dormers stand clear
of each other's eaves; the windows and the door of a hall fit under its
walls. A town wall stands on the east edge of its rectangle, and what
stands z up casts its shadow 0.4 z to the east, where 1.875 tiles are its
reach: so a wall with its merlons is no higher than 4.6875, and a tower on
that wall no wider than its shadow has room for.

A record is not all that a building gets: a house is still laid out in its
rectangle. Where that has no room, a tower stands lower, a gable to the
street is narrower, a house has fewer chimneys or dormers, or the house is
refused with the size it needs (`a house 6 x 4 in the architecture 'steep
thatch example' needs 5 tiles of height at least`); the towers of a town
wall get lower roofs, and then stand lower, where their shadows would fall
out of reach. Every volume stays inside its rectangle on the screen and its
shadow within the reach, to the east and to the south, in every
architecture.

Two rules of fronts are lines of the record. The classic architecture lets
no two of a kind stand alone as a pair (two dormers, two chimneys that are
mirror images about the middle of their ridge, two lit windows that are
mirror images about the door: a third joins them, or one goes); `house
pairs` is how often a house lets such pairs stand, 0 in the classic
architecture and 1 in the other built-in ones. And every classic front is
its own mirror image about its door; `weight front` gives `aside` its
share: the door of the main front then stands a few bays to one side.

**The built-in architectures.** `tilegen architecture --print` writes them
as they are in the source (`architecture_builtin.cpp`), with a note on every
line; each says what it changes of the classic one.

| name | what it builds |
| --- | --- |
| `classic` | the houses as they always were: roofs of pitch 0.9, storeys of two metres, a window to a metre of front |
| `steep thatch` | low walls of stone under steep thatch that comes far down; small windows set wide apart; stout round towers |
| `tall pantiles` | tall narrow fronts of two high storeys with large windows, under shallow roofs of pantiles with hardly any eaves; thin chimneys |
| `boards and porches` | houses of boards with their gables to the street and a porch before the door, under shakes; tall windows with shutters |
| `slate spires` | very steep roofs of slate, towers and turrets under tall thin cones, dormers in rows; narrow windows close together in walls of stone |
| `broad hips` | low wide houses under broad hipped roofs of shallow pitch whose eaves reach far out; wide low windows set far apart; broad low chimneys |
| `brick rows` | plain houses of brick, two storeys under slate, their windows close together in even rows; dormers in rows and tall chimneys |

**In a map.** A line `architecture NAME` gives every building of the map
that architecture, and a building may name another, last on its line:

```
architecture steep thatch
building house 1 3 6 6
building house 8 3 7 6 plan tower architecture slate spires
building house 16 2 6 7 architecture generated-12
```

The name is a built-in one, one that the map defines itself (`define
architecture NAME ... end`, anywhere in the map), one of a file read with
`--archetypes FILE`, `generated-N` (the architecture that seed N makes) or
`generated` (that of the map's own seed). A name that is not known is
refused with its line and the names there are. A map that is written
(`write_map`, `tilegen bake`) carries the records it uses, so that it reads
back alone and draws the same; the JSON of a baked map says its
architecture (`"architecture": "steep thatch"`) and that of a building in
another, and says nothing for the classic one. On the command line,
`--architecture NAME` puts a sample scene or a map in an architecture: the
sample scenes are then laid out for it (the lamps of the town and the goods
of the works stand by the doors the houses and halls have in it). In C++ a
`Building` holds the number of its architecture (`Building::architecture`, 0
the classic one, `register_architecture` for a record of one's own),
`set_architecture` gives a map another one, `sample_map_in` a sample scene
in one, `read_records` and `write_record` read and write the text, and
`check_architecture` and `try_architecture` say whether a record can be
built and how it builds.

**From a seed.** `generated-N` is the architecture that seed N makes, and
`tilegen architecture --print generated-N` writes it as a record to paste
and change. The generator draws leanings, pushed away from the middle so
that a town is steep or shallow, tall or low, rather than something between,
and works the record out from them over the whole of the ranges above: roofs
from nearly flat to very steep, storeys from low to very tall (the upper
floor on its own: a tall floor over a low one, or a low one over a tall),
eaves from none to far out, windows from slits to large panes and from close
together to far apart, towers from stubs to tall ones, stout or thin, under
low caps or tall spires, one chimney or six, dormers alone or twelve in a
row, pairs kept out or let stand, doors in the middle or to one side; its
weights lean toward one or two plans, roof shapes, roofings and walls, so
that a town built in it hangs together. Nothing is held back for its looks:
no record is turned down or pulled back for being odd, plain or busy. A
number gives way only where what is built would not be sound, and it gives
way while the record is worked out, not afterwards:

* a rectangle four tiles high takes a house of one storey with its roof on
  the screen and its chimney within reach: the pitch, the height of the
  storey and the rise of the chimney share that room in an order the seed
  draws, the first taking what it wants (so a town is very steep or very
  tall, and both only as far as that room goes);
* a rectangle three tiles wide takes a house under its eaves with a front
  wide enough for its door: the eaves and the widths of the door and the
  windows share that room the same way;
* a door fits under its storey and half of it shows under the eaves, windows
  and slits fit under their storeys and within their bays, dormers stand
  clear of each other, a chimney stands within the roof under it;
* halls, town walls and modules follow the houses as far as the rectangles
  of the sample scenes have room for them, and a town wall as far as its
  shadow stays in its reach.

Every length lands on the grid that keeps a front its own mirror image on
tiles of 16 pixels. The record is then tried on what it builds: 200 settled
houses from 3 x 4 to 12 x 10 tiles must each fit or be refused with a
reason, nine in ten at the least must fit, every house that fits must keep
the invariants of houses (inside its rectangle on the screen, its shadow in
reach, one door on the street with nothing before it, its fronts and
dormers laid out as its plan says), and the sample scenes must build in it.
Only if that trial fails is a record repaired: what takes room is calmed a
quarter of the way toward the classic numbers, a round at a time, and if
four rounds are not enough the seed draws again. Of the seeds 1 to 100 none
needs it: all are kept as they were first drawn, and all 200 houses fit in
each. All of it is deterministic.

![A piece of the town in twelve generated architectures](docs/tiles/architectures_generated.png)

**With the tool.**

```
# one street in every built-in architecture at 32 and 16 pixels, a hall, a town wall and a module in each,
# and a piece of the town in each
tilegen architecture --out out
# the same for the architectures of a file of your own; or for one alone
tilegen architecture --archetypes docs/tiles/architecture_sample.txt --out out
tilegen architecture --architecture "slate spires" --out out
# a piece of the town in the architectures that the seeds 1 to 24 make
tilegen architecture --generate 1-24 --out out
# the built-in records with a note on every line; one record whole, to paste
tilegen architecture --print
tilegen architecture --print generated-7
# read a file: its architectures, how many of 200 houses fit in each, whether the sample scenes build
tilegen architecture --check docs/tiles/architecture_sample.txt
# the town baked in an architecture: built in, from a seed, of a file
tilegen bake --scene town --architecture "steep thatch" --out out
tilegen bake --scene walled --architecture generated-7 --tile 16 --out out
tilegen bake --scene town --archetypes docs/tiles/architecture_sample.txt --architecture "long low barns" --out out
# the town in an architecture, in every palette
tilegen buildings --architecture "broad hips" --out out
```

`docs/tiles/architecture_sample.txt` holds two architectures of one's own to
start from: one that says what it changes of the classic, one that starts
`like` a built-in one.

What a record does not hold stays as it was for every architecture: how
things are drawn (the banded tones, the one light, the shadows in two
steps, crisp pixels at 16), the one view, the kinds of shape there are (the
plans, the forms of roofs, of openings and of ornament), and details below
the reach of a record (the reveals of windows, the window of a gable, how
far dormers stand back, how far apart chimneys stand, the steps, gutters
and caps of a house, the fittings of halls, ramparts and modules). The
tests `architecture_records`, `architecture_classic`,
`architecture_houses`, `architecture_apart`, `architecture_maps` and
`architecture_generated` check that every record reads back from the text
it is written as, that every key and weight is refused out of its range
with its line, that the classic record is the numbers the houses always had
and a twin of it under another name draws the same pictures, that houses in
every built-in architecture and in those of sixty seeds keep the invariants
of houses (the rules against pairs where the record says so), that every
pair of built-in architectures differs clearly in what it builds (in two
measures at the least, one of them of shape and proportion), that maps with
architectures read back and bake as they are drawn, and that the generator
keeps its rules for a hundred seeds and repairs a record only when its
trial fails.

### Lines

A line runs across tiles: a fence, a railing, a low wall, a pipe, a conduit,
a track. It lies in a layer of its own over the ground, and a tile of it is
named by the sides the line leaves it by, its **mask**:

    N 1, E 2, S 4, W 8

So every kind of line has 16 shapes: 0 is no line, 1, 2, 4 and 8 are ends,
5 and 10 run straight on, the others turn, branch or cross. On a map the
tiles of a line are given, and the mask of each is its neighbours on the
line: the usual rule of autotiles.

![Lines: fences of rails and of pickets, a railing, a wall of dry stone, copper pipes, a conduit, a track and poles with wires](docs/tiles/lines.png)

| kind | designs | what it is | fittings of straight tiles |
| --- | --- | --- | --- |
| `fence` | `rails`, `pickets` | wooden posts at every node and halfway, two rails behind them; or white pickets between posts. Wood greys with the weather, paint flakes, moss climbs old posts | a stout post with a cap; a broken rail (or a picket gone, lying in the grass); a sign on a post |
| `railing` | `iron`, `green` | iron bars with a top rail and a low one, between posts with knobs, on a kerb of stone; it rusts | a lamp on a post (lit at dusk); a post with a ball |
| `wall` | `dry` | a low wall of dry stone, knee high: stones in courses of several heights without mortar, capstones along its top; moss with the years, snow on its top | a stile of stones that stick out as steps; a through-stone; ivy |
| `pipe` | `iron`, `copper` | a round pipe on low brackets; a cast box where runs meet, a blind flange at an end; iron rusts from below in patches, copper turns brown and then green along its top | a flange with bolts; a valve with a hand wheel (a ring with spokes); a valve with a lever |
| `conduit` | `cyan`, `amber` | a ribbed casing of the machine age with a channel of light along its top, in which pulses run east and south in the loop of eight frames of the decks; junction boxes with a strip of light that blinks; grime along its low side | a coupling; a vent; a panel with a bar that fills and empties |
| `rails` | `mine`, `ballast` | two rails on sleepers: the narrow track of a mine, or one on a bed of ballast. A curve is a quarter circle inside a tile with two neighbouring sides; at a branch both curves leave the straight track; a crossing crosses; an end has a buffer stop, striped on the face the track comes up to | fishplates at a joint; a lever stand; a new sleeper |

**The view.** A line runs on the ground of the map, where the map puts it: a
row of the ground is a row of the screen, so its seams across tiles are where
they always were and it meets its neighbours as it did. What stands along it
is seen in the view of what stands, as houses and objects are (see
Buildings), anchored at the front edge of each tile: a post, a pole, the face
of a wall, a kerb, a pipe on its brackets show as tall as they are, and what
is so many pixels deep from north to south (the top of a wall or of a
conduit's casing, a kerb, a box where runs meet, the gauge and the sleepers
of a track, the cross-arm of a pole) shows half as many rows. A pipe from
west to east is a cylinder lying along it, a hand wheel that lies level on a
valve an ellipse twice as wide as it is deep. What repeats along a line or
across a top (posts, pickets, bars, sleepers, ribs, courses and joints, the
rails of a track) stays laid out in rows and columns of the screen, so that
it reads as it did, at 16 pixels too; a line from north to south looks as it
did. Shadows fall by the view's light, 0.4 of the height to the east and 0.2
of it to the south on the screen; the tones of faces are those they were
designed in.

**What a tile may know.** Inside a tile the runs meet at its **node**: in the
middle of the tile across and, for a line that stands up, low in it (on row
25 of 32 for a fence), so that a post standing there stays in its own tile.
A tile is drawn from two kinds of pieces:

* its **node**: what the tile draws by itself from its own mask and fitting (a
  post, a junction box, the curve of a track); it stays inside the tile, as
  far from its edges as the anti-aliasing of the ground tiles reaches (3
  pixels at 32, 2 at 24, none at 16, where nothing is smoothed);
* the **runs** across its edges: what lies between two nodes (rails between
  posts, a pipe on its brackets, the courses of a wall). A run depends on
  nothing but its edge: the kind, the design, the world (biome, style,
  weather, seed) and the size of the tiles, not where it lies. It stays in
  the two tiles of its edge. What stands up in a run from north to south
  shows in the tile above it: that is that tile's own edge to the south, so
  it knows it.

So two tiles that agree on an edge fit together there, every tile of a set
fits every other with the same edge, and a line put together from its tiles
is the line drawn whole, in every frame. The shadow of a line falls down and
to the right (0.4 of the height across, 0.2 down), in two steps, and stays
in the tiles of its piece. Fittings sit at nodes, never across an edge.

**Fittings.** On a baked map the fittings of a line come from an automaton:
every straight stretch of it (tiles of mask 5 one under another, or of mask
10 side by side) is a row of cells of rule 90, run for a few steps from a
start that is its own mirror image, as the windows of a front are; a cell
that lives alone gets a fitting, the same at both ends. Most of a line stays
plain, and its fittings lie symmetric along each stretch. In a static set
every fitting is a cell of its own.

**Patterns.** The middle of a straight tile of a wall of dry stone without a
fitting is laid in one of four patterns. Pattern 0 is the stones as the runs
lay them; each of the others takes, in every course of the face and along
the capstones, the stretch between the first joint that lies as far in from
the tile's edge as the anti-aliasing reaches and the last such joint, and
lays it anew in a way of its own. The joints at the ends of the stretch are
the runs' own, so what crosses the edges is as before and the seams hold, but
the wall no longer repeats tile after tile, and the patterns differ at a
glance, at 16 pixels too:

* 1: the coping of stones set on edge, narrow and of two tones, every other
  one a pixel lower than the next, so that the line of the top goes up and
  down; the top course of the face under it of narrow stones too;
* 2: a course of big stones: every stretch of the face one long stone,
  dressed (smooth and pale, lit along its top), and the capstones long flat
  slabs;
* 3: stones of the sizes of the runs, but one big stone of another tone, pale
  and warm, two courses high in the middle of the face, and a capstone of
  that tone.

On a baked map the pattern of a tile is a hash of the seed, the line and the
tile's place, not the automaton of the fittings: stones keep no rhythm. In a
static set every pattern of mask 5 and of mask 10 is a cell of its own, after
the fittings.

**Static sets of lines.** `tilegen set --lines KIND` (with `--design`,
`--tile`, `--style`, `--biome`, `--weather`, `--seed`) writes the 16 shapes,
then each fitting of mask 5 and of mask 10, then each pattern of mask 5 and
of mask 10, and all of that again for every other frame of a line that moves
(F is the number of fittings):

    index = mask                                         (variant 0, pattern 0)
          = 16 + 2 * (variant - 1) + (1 if mask is 10)   (variant k of mask 5 or 10)
          = 16 + 2 * F + 2 * (pattern - 1) + (1 if mask is 10)   (pattern p of mask 5 or 10)
    cell  = frame * cells_per_frame + index;   column = cell % 16, row = cell / 16

The JSON lists every tile with its `mask`, `variant`, `pattern` and `cells`,
the names of the fittings and the number of `patterns` (1 for a kind without
them). The `.tsx` holds an **edge set** (a Wang set of `type="edge"`) with one
colour, the line: every tile carries it on the edges its mask crosses, so that
Tiled's terrain brush draws lines with the set; the fittings are tiles of
their own shapes, less likely than the plain ones, the patterns as likely, and
the tiles of the conduit have their animations. `<name>_sample.png` and
`<name>_sample.json` are small maps of the line drawn whole, to check a lookup
against.

**On a map.** A map may have lines after its layer of ground: a line `lines
KIND` (and the design, if not the first), then a row of characters for every
row of tiles, `#` where the line is and a dot where it is not (such a row is
not a comment); several lines may follow one another. A tile of a line needs
a neighbour on it.

```
lines fence pickets
#####.......
#...#.......
##.##.......
```

**Into machines.** A pipe meets the machines it ends beside: a tile of a pipe
with one neighbour on the line, next to the ground of a boiler, a tank, an
engine or a machine, runs on into it, as if the line went on there: its mask
has that side too (straight on if the object stands there, else the first of
east, south, west and north where one does), so the pipe reaches the edge of
the object's ground, and the object, drawn after the lines, takes it in. The
line and the object stand in one view, and the object's inlet is the line's
own section (`line_section`: a pipe the same cylinder, a conduit a casing
with the line's sides), so the two meet to the pixel. In C++
`LineGrid::into` holds those sides; `line_grid(spec, k)` works them out from
the map's objects (`object_takes_pipes` says which kinds), and the JSON
gives every tile its whole mask.

The baker draws each line as a layer of its own tiles after the ground and
before what stands, every different tile once, those of the conduit in eight
frames. The JSON lists it as a layer of `kind` `"lines"` with its `line`, its
`design`, its `fittings` and its `patterns`, and for each tile its `mask`,
`variant`, `pattern` and `cells`; the map for Tiled has it as a layer of
tiles. The things of the detail layer keep clear of the tiles of lines.

**Poles with wires** span many tiles, so they are drawn whole like the
buildings: a map line `poles X0 Y0 X1 Y1 ...` is a path of tiles, and a pole
stands at each point of it and every six tiles or so along it, about seven
tiles high on the screen, with a cross-arm across the line, insulators (small
stacks of glass) on its ends and on the top, and three wires hanging in a
catenary from pole to pole. Their shadows fall long on the ground, in two
steps. A pole stands where the map puts it and as tall as it is; a cross-arm
that lies across a line from west to east shows half as deep as it is long,
so the wires at its ends hang half as far apart on the screen as they did,
and a span and the sag of its wires go by their length on the screen. A line
that runs from north to south looks as it did: it shows its cross-arms face
on, its wires running up the screen, each pole a little in front of the one
behind it. The baker cuts them into a layer `poles` after what stands; a pole may
not stand on a building or an object, and things keep clear of the poles and
their wires.

The sample maps have lines where they belong: in the village a field in a
fence of rails, a garden in white pickets and a pen of dry stone; in the
town railings along a quay by the canal and pickets across the gardens
between the houses; at the works a railing round the pit and one along the
far bank, copper pipes across the yard (two run in under the halls, and a
second main along the front of the plant feeds a boiler, a tank, an engine and
machines) and poles with wires; in the station conduits across the plating, and a main along the front
of the plant of its yard with a branch up into each console, rack, coil and machine. The sample map `mine`
has tracks from two adits under a mesa down to a yard, with a siding, a
crossing, buffer stops and poles, one line of them from north to south over
the siding. `tilegen lines` writes every kind and design at the three sizes
in four worlds and two styles, the static sets, the conduits in motion, the
poles (a line that turns twice, one from north to south, one round a
corner), and the sample maps with lines.

In C++, `tiles/lines.hpp` has the kinds (`line_kinds()`), `LineDrawer` (a tile
by its mask, fitting, pattern and frame; a map of a line drawn whole or from
its tiles), `fit_fittings` (which chooses the patterns too) and the poles;
`tiles/sheets.hpp` has `LineSet` with `line_set_json` and `line_set_tsx`, and
`line_grid(spec, k)`: a line of a map as the baker lays it out.

### Objects and machines

Objects stand on a map among its buildings, at their scale: crates, barrels,
street lamps, signs, goods piled up by a door; boilers, tanks, engines, and
machines that are no particular machine, generated whole from a seed; and
the plant of a station: consoles, racks of cabinets, antennas, coils, and
machines in the look of a station. These thirteen kinds are made by hand;
besides them a thing may be a record in text, written by hand or made by a
craft from a seed, and is then a kind of object as they are (see
[Things as records, and crafts](#things-as-records-and-crafts)). A map lists
its objects after its keys:

```
object crate 4 7 stack 2
object goods 9 7 3 1 high 3
object sign 14 8 shows arrow points east
object boiler 2 12 4 1 make riveted stack brick size large
object machine 8 12 3 1 body upright
object console 3 20 2 1 screens row shows grid
object rack 6 20 3 1 rule 30 light lime
object antenna 10 20 2 1 make mast
object coil 14 20
object machine 17 20 2 1 make station
```

that is the kind (or the name of a thing of a record, or its role in the
map's craft), the top left tile, the width and the height in tiles if
they are not the kind's own, then any of the kind's choices and `seed`. What
a map leaves out, the seed chooses, in a fixed order and the same at every
size of tile. The rectangle of an object is the ground it stands on: no
building, no other object and no pole may stand on those tiles. Objects are
seen in the view of what stands, as houses are (see Buildings): a tile of
their ground is a metre across and two metres back, so most kinds stand on
one row of tiles, and what is less than two metres deep stands at the front
of it, its height over the back of it on the screen. What stands
up is drawn above the rectangle, as high as the kind reaches (`reach`: 96
pixels at 32 for most kinds, 112 for a boiler with its stack and steam, 144
for a tank of 4 m, 128 for a machine, 160 for an antenna and for a coil with
its arcs; in proportion on smaller tiles), and
its shadow falls within the reach of buildings. The things of the detail
layer keep off every pixel that an object draws in any frame of its loop,
with its shadow and its steam: a thing is left out where its picture would
lie on one, so that nothing covers an object, and a thin one (a lamp, a
sign) keeps no more than its own pixels clear.

| kind | tiles | what it is | choices |
| --- | --- | --- | --- |
| `crate` | 1 x 1 | a crate of 0.8 m, of boards with battens and a brace, or bound with iron; one to three stacked | `make` (`boards`, `iron`), `stack` (`1`, `2`, `3`) |
| `barrel` | 1 x 1 | barrels 0.6 m across and 0.9 m high, of staves with hoops or an iron drum, one or two to a tile | `make` (`staves`, `drum`), `count` (`1`, `2`), `paint` (of a drum: `green`, `blue`, `red`, `ochre`) |
| `lamp` | 1 x 1 | a street lamp 2.8 m high: a lantern on an iron post with a bar for a ladder, or an electric lamp, a globe at the end of an arm. By day the glass of the lantern shows the sky, pale panes in a dark frame, in two tones; lit at dusk, its light flickering a little in the loop of eight frames | `make` (`lantern`, `electric`) |
| `sign` | 1 x 1 on one post, 2 x 1 on two | a board that shows an arrow, bars or nothing; never letters | `shows` (`arrow`, `bars`, `blank`), `points` (`east`, `west`), `paint` (`green`, `blue`, `red`, `ochre`) |
| `goods` | 1 x 1 to 3 x 1 (its own size 3 x 1) | crates, barrels and sacks on cells a metre square, two rows of them to a tile: crates three high only on the back row, with something before them, two on the front row | `high` (`1`, `2`, `3`: the highest stack) |
| `boiler` | 2 x 1 to 4 x 1 (its own size 3 x 1), lying east and west | a drum on a firebox of brick with a coping of stone, its seams and rows of rivets round it and along it; a stack at one end on its smokebox; a steam dome; a panel of rectangular meters (three, or one at 16 pixels); a valve on its front with a red hand wheel of four spokes facing the south; a safety valve with its lever and weight on top, which lets off steam in the loop of eight frames; the door of the fire near the other end, which glows at dusk | `make` (`riveted`: plates of iron; `lagged`: boards bound with brass), `stack` (`iron`: rings riveted; `brick`: banded with stone as a hall's), `fire` (`west`, `east`: the end of the door), `size` (`small`: a drum 0.75 m across on a firebox 0.8 m deep; `large`: 1.5 m on one 1.6 m deep) |
| `tank` | 1 x 1 to 3 x 2 (its own size 2 x 1) | an upright tank on four legs, as many metres across as the smaller side of its ground (its width, or twice its tiles back), cross-braced in the planes that face the south (those facing east and west would lie along the legs on the screen); courses of plates riveted along their laps, the front halves of ellipses; a ladder up its south face from the ground through its railing; a railing round its top, posts and a ring rail, an ellipse on the screen as wide all round; a square hatch where the ladder comes up | `high` (`2`, `3`, `4`: metres to the top of the railing), `roof` (`flat`, `cone`, `dome`), `paint` (`green`, `blue`, `red`, `ochre`) |
| `engine` | 2 x 1 to 3 x 1 (its own size 3 x 1) | a steam engine on a bed 1.25 m deep: a cylinder lying east and west, banded with brass, on a block, a steam chest on it; guides, the piston rod, the crosshead and the connecting rod to a crank pin on a spoke of the flywheel; the flywheel stands in a plane that faces the south, so it is a circle, its lower part in a slot of the bed | `bed` (`stone`, `iron`), `wheel` (`east`, `west`), `paint` (`green`, `blue`, `red`, `ochre`) |
| `machine` | 1 x 1 to 4 x 2 (its own size 2 x 1) | a machine generated whole on the ground of its rectangle (see below), of the works or in the look of a station | `body` (`box`, `upright`, `lying`), `metal` (`iron`, `copper`, `brass`), `paint` (`green`, `blue`, `red`, `ochre`), `make` (`works`, `station`: not left to the seed; a machine is of the works unless its map says otherwise) |
| `console` | 1 x 1 to 3 x 1 (its own size 2 x 1) | a desk 0.7 m high at its front whose top slopes up to a back that holds the screens; keys in rows on the slope, a few lit; a kick plate along its foot | `screens` (`wide`: one wide one; `row`: three and more), `shows` (`text`, `trace`, `grid`), `light` (`cyan`, `amber`, `lime`), `make` (`light`, `dark`: its plating), `size` (`small`: its back 1.75 m high, 0.9 m deep in all; `large`: 2.2 m, 1.7 m) |
| `rack` | 1 x 1 to 4 x 1 (its own size 2 x 1) | a row of cabinets 2 m high (one, or three and more), each door with a bank of lights in eight rows, vents at its foot and a handle; a cable tray along the top | `rule` (`30`, `110`: the automaton of its lights), `light` (`cyan`, `amber`, `lime`), `doors` (`solid`, `mesh`), `make` (`light`, `dark`) |
| `antenna` | 1 x 1 or 2 x 1 | a lattice mast of four legs that taper, cross-braced (4.7 m on two tiles, 3.4 m on one), a whip on a loading coil, or an array of rods of graded length in a frame on a pole; one light at the top that blinks | `make` (`mast`, `whip`, `array`), `light` (`red`, `amber`), `paint` (`plain`; `bands` of red and white) |
| `coil` | 1 x 1 or 2 x 1 | a coil wound with fine turns of wire on an insulator and a base, a ring on top (2.2 m, 2.8 m on two tiles); arcs leap from the ring | `base` (`box`, `drum`), `wire` (`copper`, `brass`), `arcs` (`cyan`, `white`) |

Goods are laid out by Eden growth on cells a metre square, two rows of them
to a tile of their rectangle (a tile is two metres back): from a cell on the
back row, each step takes a cell next to those taken, at random, until most
of it is taken, its front row too. The cells taken first hold the highest
stacks, crates stand three high only on the back row, with something before
them, and two high on the front row (three in the open, alone, look like a
pillar), and a stack in front of another is lower than what stands there (a
barrel, which stands on the ground, counts as one crate; a single crate is
lower than a cell is deep and may stand before anything), so the pile falls
toward the front and hides nothing behind it.

**The flywheel** turns once round in the loop of eight frames, so frame 8 is
frame 0 and everything it drives comes round with it: the crank pin on its
spoke, the connecting rod, the crosshead on its guides and the piston rod.
It has three spokes: turned an eighth of a turn a frame, a wheel of four
spokes would flicker between two pictures and one of six would seem to turn
backward, as wheels do on film; three turn forward. Its spokes meet in its
middle with no hub of their own, and between them it is open, to the light
too: its shadow and its shade show the spokes.

**A generated machine.** A small grammar, driven by the seed and the
rectangle, chooses a body (a box, an upright drum, or a drum lying east and
west on two saddles) and up to two more volumes: a pair of side boxes (or
drums beside an upright drum), something on top (a dome, a cone, a hopper
heaped with grain, a housing, a lean pipe stack with a cap), or a plinth
under it all. Every volume stands on the line from north to south through the
middle of the rectangle, or has its mirror image across it. The faces that
show (the south faces of boxes, the fronts of drums along the arc, the south
side of a lying drum down the arc) are cut into cells a quarter of a tile
wide, in rows. Which cells hold something is a row of rule 90 or 150, run
down the rows from a start that is its own mirror image, as the windows of a
front are, the start tried afresh until a fifth to a half of the face holds
something: so every row is its own mirror image, and calm faces outnumber
busy ones. What a run of live cells holds depends on its length, its row and
whether it stands on the middle, never on its side: three cells and more a
grille of louvres, a strap of rivets or a bank of meters; on the middle a
meter, a hatch (two cells: one wide hatch, never two meters), or, once in a
machine and in the middle column only, a valve with a hand wheel (standing
out of its cell toward you and raised as many rows as that brings it down,
so that it shows on its own cell and hides nothing of the rows above and
under it); a pair of short runs
off the middle pipes or straps; on a side volume (whose mirror
image is the other side) grilles, straps and pipes only. A pipe runs down a
face for two rows at least, to the foot of its volume, and where a side
stands beside the body it crosses over to it. Paint and metal come from the
seed: iron, copper or brass, painted green, blue, red or ochre; paint flakes,
iron rusts, copper browns and greens, and grime gathers at the foot with the
years. So every machine is its own mirror image, but for the light, and no
two seeds make the same one.

**The plant of a station.** What glows (screens, keys, lights, a beacon, arcs,
a core) is drawn in the inks of light, brightest at dusk and two tones dimmer
by day, so that it reads at dusk and does not swamp the picture by day; it
casts no shadow, and no shade or outline darkens it. A *console* is a desk
whose top slopes up to a back that holds its screens: one wide screen, or a
row of three and more (two of a width, side by side, would stare). What a
screen shows is drawn by rule 30: lines of text as bars (words its runs of
live cells, none of a single pixel), a trace that wanders across it as two
rows of it say (up, down or on), or a ruled grid with columns standing in it;
never a circle. Its keys are rows of small rectangles on the slope, a few lit
where two rows of rule 30 agree; a row never shows exactly two lit (of two,
the second is put out).

A *rack* is a row of cabinets, one or three and more, each door with a bank
of lights in eight rows. Rule 30 or 110 runs the lights, a generation a
frame; these rules do not come back to where they started by themselves, so
each runs on a ring as wide as the bank, from a start whose orbit comes back
in eight generations (a period of 8, 4 or 2, never 1: the bank must change).
The starts are tried in an order the seed gives (a permutation of all of
them), and a start is taken only if no generation of its orbit shows none or
two lit lights: so every row of a bank shows one lit light or three and more
in every frame, and the banks of three cabinets side by side never show two
together either. The bank is as wide as the door has room for at 16 pixels
(a pixel and a gap a light), if the rule has such orbits on a ring that wide;
else it is narrowed to the widest that has: rule 30 has them on rings of 4, 7,
8 and 12 (those of 8 show two lights), rule 110 on 4, 8 and 12, so the banks
are 4 wide, and 7 on a rack of four tiles run by rule 30. Row k of a bank in
frame f shows generation f + k: the bank scrolls up a row a frame, and frame 8
is frame 0.

An *antenna* is a lattice mast (four legs that taper to its top, a tie and a
cross of braces in each section of its south and north faces; those of the
faces that look east and west would lie along the legs on the screen), a
whip on a loading coil, or an array of rods in a frame on a pole, with one
light at its top that blinks, two frames of eight. The mast stands 4.7 m on
two tiles, not 6: its shadow falls 0.4 of its height to the east, and from
the top of its reach (160 pixels at 32) that is the 64 pixels of
building_reach.

A *coil* is wound with fine turns of wire, each a level ring round it and so
the front half of an ellipse on the screen, on an insulator and a base, with
a ring on top: a torus whose hole is capped flush with its top, so that it
shows a lit crest round a plain cap and no dark middle (at 16 pixels, where
its top is a row or two inside the crest, one plain lit plate). Arcs leap from it,
grown by diffusion-limited aggregation on a grid of cells a sixteenth of a
tile (so they are the same at every size): from a few points of the ring's
edge, walkers set off one after another from a circle round it, wander a
cell at a time (one step in five toward the ring), and stay where they touch
an arc, as a twig of it; the ring takes in those that reach it, so the arcs
grow outward from their tips. Grown so, the arcs are a dense crown, more coral
than lightning, so only the longest streamers are kept: the tip farthest from
where the arcs start, with its path back, then one after another the farthest
whose path adds a branch of its own at least five twigs long, four in all;
the fuzz between them is cut away. The arcs of frame f grow from a seed of f
mod 8, so frame 8 is frame 0; how many walkers set off differs from frame to
frame, and some frames show few. Each twig is drawn as a line of a pixel to
the twig it grew on; what stands nearer than the arcs (the front of the ring)
hides them.

*Machines of the station* (`make station`) have the grammar of the others,
mirrored, their cells a row of rule 90 or 150, but the materials of a
station: plating in plates half a tile square (light for iron, dark for
copper, light with hazard trim for brass), vents for louvres, lit readouts
for meters (panels round an upright drum, where a row of cells bends into the
front half of an ellipse), strips that are lit only alone on the middle of a
flat face, hazard stripes along a plinth, cables for pipes, lights in lime,
cyan, crimson or amber for green, blue, red and ochre; no valve. On the
middle of the body's face stands a core: a slot, upright on the middle (lit
round an upright drum as an upright rectangle), or a band across a box or
along a drum that lies; never round. It glows by a cyclic automaton of eight
states on a torus of 16 x 8 cells (a cell a sixteenth of a tile), run from a
start the seed gives until every cell has come to move on a state at every
step (391 random starts of 400 settle so within 400 steps; it tries 32, and
failing all, would take waves in step): frame f shows each cell's state plus
f, so frame 8 is frame 0. Its tones run 6 to 8, a shimmer
with no dark marks in it.

![Objects: crates, barrels, lamps, signs and goods; a boiler, a tank, an engine and generated machines; consoles, racks, antennas, a coil and machines of the station; by day and at dusk at 32 pixels, at 16, in frost](docs/tiles/objects.png)

Nothing of an object looks back like a face. A meter is a rectangle (at 16
pixels a light face with no mark in its middle, where it would be a pupil),
a wheel or a valve has spokes and no hub, and no bank of lights shows two in
a row; a console shows one screen or three and more, an antenna one light; a
core is a slot or a band; the ring of a coil is capped.
Mirror symmetry makes pairs, and a mirrored pair of round things reads as a
pair of eyes, so round things (wheels, valves, hatches, lamps, a top or an
end with a mark in its middle) stand on the middle, alone, or in rows of
three or more; two drums side by side have plain tops; a hopper is heaped
with grain rather than a dark mouth.

Objects are built of solids, as houses and the stack of a hall are: boxes,
cylinders that stand or lie, round bars in any direction (braces, rungs,
rods), cones, pyramids, domes, discs and rings, in the view of what stands
(see Buildings). A pixel shows the first point of a solid that its ray
meets, coming from the viewer, and keeps how near it is along the ray; only
a nearer point may take its place, so a nearer part stays in front whatever
the order the parts are drawn in. The head of a barrel, the top of a drum or
a tank and a ring rail are level circles, so ellipses twice as wide as they
are deep, and the hoops, ribs, bands and courses round them are the front
halves of such ellipses; a wheel that stands in a plane facing the south is
a circle. The skin of a solid knows where each of its points lies on the
surface, around and along, so boards, staves, hoops, plates, rivets and
courses of brick follow the surface as it turns; a line of a pixel that lies
across a top (a rim, a seam, the slats of a grille, the edge of a hatch) is a
row of the screen, and so are the seams along the top of a drum that lies,
where it is seen from above. Tones lie in bands by the angle to the light, as
the objects were designed: a top is lit, the west of a round side lighter
than its front, its east in shade; a drum lying east and west takes finer
bands from its top to its foot and a line of highlight a little below its
top, or it would read as a box. Metal catches a hard highlight where it
turns the light toward the viewer, an outline holds an object against the
ground, and where one part stands between the light and another, the other
is shaded. Shadows fall on the ground as the poles' do, 0.4 of the height to
the east and 0.2 of it to the south on the screen, in two steps, worked out
ray by ray. Every object is drawn anew at 16,
24 and 32 pixels, and at 16 what would not read is left out (the brace of a
crate, the boards of a barrel's head, the weave of a sack, rivets, the back
braces of a tank). Wood greys and paint flakes with the weather, iron rusts,
mostly where it is turned from the light, grime and moss gather at the foot
in an olive of little colour that reads as such in every biome, and in frost
snow lies on what faces up.

The sample maps have objects where they belong: at the works, goods on the
apron beside the doors of the halls (a pile a tile deep, two rows of cells;
the first hall that has room has one if the seed gives none), the way in and
a tile either side of it clear, and in the yard a large boiler, a tank, an
engine and three machines in a row, each on one row of tiles (a tank three
metres across on two), their fronts on one line, off the walk to the bridge
and the pit; a second copper main runs along in front of them (joined to the
first at the edge of the yard), and a branch of a tile comes up from it to
the middle of each one's front and runs on into it. The station (28 x 26
tiles) has a yard below its lower deck: two consoles (the first large), a
machine of the station, a rack, a lattice mast, a coil, a second machine and
a smaller antenna in a row, each on one row of tiles, their fronts on one
line, a tile apart (the coil two, for its arcs), off the deck that runs from
north to south; a conduit runs along the yard in front of them, and a branch
of a tile comes up from it into each but the antennas.

A line that runs on into an object meets it. The line's own tile ends at the
edge of the object's ground (see line_grid), and the object carries the line
on from there to its face, or in under it where it stands on legs: an inlet
in the line's colours and at its height (a pipe of its radius, copper that
browns and greens or iron that rusts as the line's own does; a conduit's
ribbed casing, its channel dark where it goes in), cut off at the edge on the
screen where the line's tile shows the rest, and casting no shadow beyond
the edge (the line casts its own). So no ground shows between a pipe and the
boiler, tank, engine or machine it feeds, nor between a conduit and a
console, rack, coil or machine. Steam is drawn in depth: its puffs are round
clouds over the valve they rise from, and what stands nearer than a puff (a
stack, the valve itself) hides it. In the town, lanterns along the quay
and lamps along the two upper streets, one kind to a street, their rhythm
along a run of tiles a row of rule 90 from a start that is its own mirror
image, none within two tiles of another, none in the columns of the door of
the house just north of it nor a column either side (such a lamp takes a dead
cell of the rhythm next to it, or is left out), and signs where the street
from the north crosses them. At dusk the lamps are lit (see the town at dusk,
above) and the doors of the fires glow. (The picture of the works stands with
the grounds of the machine age, above.)

On a baked map the objects are drawn with the buildings, from north to south
by the foot of their fronts, each over what stands behind it, and cut into
tiles in one layer `standing`: a lamp in the street stands in front of the
house behind it; the inlets of the lines are drawn with the objects they run
into. The JSON lists every object with its choices (`objects`),
and the map for Tiled has them as an object group, each with its kind, the
rectangle of its ground in pixels, and its choices and seed as properties.
In C++, `tiles/objects.hpp` has the kinds (`object_kinds()`,
`object_choices()`, `object_reach()`), `draw_object`, `draw_standing`
(buildings and objects together, with the inlets of a map's lines,
`ObjectInlet`, which `map_inlets` in `tiles/sheets.hpp` finds),
`object_keep_out` (the pixels things keep off), `object_takes_line` (which
kinds a pipe or a conduit runs on into) and `object_frames`; `line_section`
in `tiles/lines.hpp` says where a pipe or a conduit lies across its tile.
`tilegen objects` writes every kind with all its choices at 32, 24 and 16
pixels in four worlds and two styles, contact sheets of forty generated
machines of ten sizes at 32 and at 16 pixels, of the works and of the
station, the sample maps with objects at the three sizes (the works, the
town, the mine, the station), and the loops of the lamps at dusk, of boilers
letting off steam, of engines turning, of the lights of racks, of the light
of antennas, of the arcs of coils and of the cores of machines of the
station, by day and at dusk.

### Things as records, and crafts

The thirteen kinds above are made by hand, each by code of its own. A thing
can also be a **record** in text: stacks of volumes with a dress, on a
ground of up to three tiles by three and up to five metres high. The code
keeps a kit of volumes, limbs, layouts, motions and dresses that are drawn
well at every size of tile; the record says which of them, in what order and
in what proportions. A **craft** is a second record: the way one world makes
its things, its materials, its curves, how slender and how large it builds,
what feet and caps, arms and joins and ornament it uses, what moves, what its
lights are, and how it makes the thirteen hand-made kinds. A craft and a seed
write the records of a whole catalogue: that world's containers, lights,
markers, monuments, machinery, vessels, instruments and carts. Both records
are read and written with those of biomes and archetypes (see Biomes and
archetypes of your own): in a file given with `--archetypes`, or in a map
between `define` and `end`.

![The built-in things by their roles, at 32 pixels by day and at dusk, and at 16](docs/tiles/craft.png)

#### A thing

```
define object urn
note a turned jar of clay on a low foot: a round belly, a narrow neck and a lip; a band and a frieze of paint, two ears
role container
ground 1 1
paints black white
part drum wide 0.3 tall 0.06 of clay
part turned wide 0.66 tall 0.64 foot 0.4 belly 0.45 neck 0.45 lip 0.5 hollow 0.7 of clay
band at 0.28 tall 0.04 of paint
frieze at 0.6 tall 0.12 rule 90 of trim
lugs handle at 0.82 size 0.14 of clay
end

define object candelabrum
note a stand of brass that forks into three, a candle on each; the outer ones lower
role light
part slab round wide 0.4 tall 0.06 of brass
part post wide 0.06 tall 0.9 of brass
part slab round wide 0.16 tall 0.04 of brass
fork row count 3 spread 0.2 fall 0.3
part post wide 0.05 tall 0.3 of brass
part drum wide 0.12 tall 0.05 hollow 0.6 of brass
part drum wide 0.06 tall 0.16 of white
part flame wide 0.08 tall 0.12 of lamp
moves flicker
end

define object net rack
note two posts with a board between them, a net hung from it to dry
role container
ground 2 1
paints blue white
stack at -0.6
part post square wide 0.1 tall 1.3 of boards
stack at 0.6
part post square wide 0.1 tall 1.3 of boards
join board at 0.96 thick 0.06 tall 0.08 of boards
hangs net wide 0.9 tall 0.8 cell 0.1 of sack
end
```

Sizes are in metres: a tile is a metre across and two back, so a record
means the same on tiles of 16, 24 and 32 pixels, and a thing is built of
solids in the view of what stands and drawn anew for each size, as the
hand-made kinds are. The parts of a stack stand on one another on its
upright axis, from the foot up; a thing has one stack, or several on its
ground (`stack`), or a group of its stacks. A line that dresses dresses the
part before it; an arm is held out by the part before it, a branch by the
arm before it, and what `hangs` after an arm hangs from its end (or along
it), each under the last; what `holds` after a part stands in it or on it.

| line | what it says |
| --- | --- |
| `note WORDS` | what it is, in words |
| `like NAME` | the first line of a record that starts from another thing: its lines stay, and those that follow change its role, ground, paints and lean and add to its stacks |
| `role R` | where scenes put it: `container`, `light`, `marker`, `monument` (a thing to look at), `machinery`, `vessel`, `instrument`, `cart` (a cart or a stall) |
| `ground W H` | the tiles it stands on: 1 to 3 across and 1 to 3 back (`1 1` if the line is left out) |
| `paints A B` | its paint and its trim, what `of paint`, `of trim` and cloth take: `green`, `blue`, `red`, `ochre`, `white`, `black`, `straw` |
| `lean X Y` | its stacks lean X metres to the east and Y to the south for each metre up (each -0.6 to 0.6; Y may be left out) |
| `takes LINE` | what runs on into it where it stands at the end of a line of a map: `pipe`, `conduit` or `both` (a made kind takes what its kind takes) |
| `stack at X back Y on N` | a stack of its own, X metres east (-1.5 to 1.5) and Y south (-3 to 3) of the middle of its ground; `on 1` stands it on the top of the first stack. The parts after it stand on it; a stack that says nothing stands in the middle |
| `group KIND count N spread S fall F turn T rule R start B` | N (1 to 12) of its stacks on the ground, S metres apart (0 to 1.5), each smaller than the first by up to the part F (0 to 0.9): in a `row`, a `ring`, a `cluster` (a spiral by the golden angle), a `grid`, a `spiral` that turns T (0 to 1) more, or on the `cells` where an elementary automaton R (0 to 255) from the start B lives. A group of several stacks takes them in turn |
| `fork KIND count N spread S fall F` | the parts after it stand N times (2 to 5) on the part before it, side by side in a `row` or a `ring`, S apart; the outer ones lower by F. Beyond the part they stand on, a yoke (a bent tube) carries them |
| `join KIND at A sag G thick T flags N tall H of MATERIAL` | joins each stack (member of a group, branch of a fork) to the next, at the part A of the height of the lower one: a `beam`, an `arch` (rising H), a `chain` of links, `cloth`, a `rope`, a `net`, a `board`; it sags G (0 to 1), N flags (0 to 12) hang from it, and what `hangs` after it hangs from each span |
| `part KIND FORM ... of MATERIAL` | the next part of the stack (see the table below); `aside X` steps it, and what stands on it, X metres to the east (-2 to 2), `toward Y` Y metres to the south (-3 to 3), of the part below; `floats G` lets it hover G metres (0 to 3) above that |
| `holds KIND FORM ... of MATERIAL` | a part that the part before it holds: in its mouth, in its cage, on its top |
| `arm KIND SIDE long L drop D rise R at F along A thick T turns U bend B of MATERIAL` | an arm from the part before it, L out (0.05 to 2) from its side, at the part F up it (0 its foot, 1 its top): `straight`, a `bracket` with a strut, a `crook` that rises R (0 to 1.5) and bends over, a `bend` that bends twice (B, -1 down to 1 up), a `curl` that curls U turns (0.25 to 3) at its end; to the `east`, the `west`, `both`, the `south`, the `north`, or `round` (four ways); thick T (0.02 to 0.2). Crooks, bends, curls, hooks and rings are bent tubes, solids of their own |
| `branch KIND SIDE ...` | an arm, with the keys of an arm, from the arm before it: at the part F along it |
| `tip KIND size S of MATERIAL` | what the arm before it ends in: a `hook`, a `fork`, a `ring`, a `knob`, a `claw` (S 0.02 to 0.6) |
| `hangs KIND FORM ... along A of MATERIAL` | a part that hangs from the arm (or the join, or the middle of the frame) before it, each under the last; `along A` (0 to 1) hangs it at that part of the arm's length, so that one arm carries several stacks |
| `moves KIND speed S amount A way W` | the part before it moves in the loop of eight frames (S 1 to 4 times round, A 0 to 1, W -1 or 1): `turn` (a wheel, a round part, a coil, a cage), `bob`, `swing` (what hangs), `flicker` and `pulse` (its lights), `drip` and `pour` (water from it into the part below, rings running out where it falls), `smoke` and `steam` (from its top), `wave` (cloth), `arcs` (lightning from its top) |
| `band at F tall H of MATERIAL` | a band round the part, at the part F up it (0 to 1): a hoop, a rim, a collar |
| `studs at F every D of MATERIAL` | a row of studs round it, D metres apart (0.03 to 1) |
| `frieze at F tall H rule N cell C start S relief R faces K free of MATERIAL` | a band of cells of C metres (0.02 to 0.5), live or not by the elementary automaton N (0 to 255); `relief 1` stands out, `-1` is cut in; `faces 1` goes over its top too |
| `pattern rule N cell C start S born B survive V states K steps P relief R faces F free of MATERIAL` | cells of an automaton all over the part: elementary by N; life-like where `born` and `survive` (0 to 511: the counts of live neighbours, as bits, that bring a cell to life and keep it alive) say so; cyclic of K states (3 to 8); run P steps (1 to 16); in relief, and over its top |
| `panel KIND rule N cell C start S free` | the front cut into cells of C metres: `panel` (fields set in), `louvres`, `hatch` (with a handle), `seam` (plates or stones side by side), `battens`, `straps`; with a rule (0 to 255), only the cells that live by it |
| `glow KIND at F tall H wide W of LIGHT` | what glows: a `slot` or a `pane` on the front, a `band` round the part, the `whole` part, a `fire` on its top; the light is `lamp`, `bulb`, `cyan`, `amber`, `lime` or `crimson` |
| `lugs KIND SIDE at F size S of MATERIAL` | a `lug`, a `handle` (an ear) or a `ring` on its sides: `both`, `east` or `west`; handles and rings are bent tubes |
| `mark arrow SIDE`, `mark bars count N`, `mark glyph rule N cells K start S free`, each with `faces F relief R` and `of MATERIAL` | a mark on the front (`faces 1` on its top, `2` on both): an arrow to the `east` or the `west`, bars (1 to 7), or a glyph, a grid of K by K cells (3 to 9) grown by an automaton; standing out or cut in; never letters |
| `liquid KIND level L of LIQUID` | a liquid in the part, `still` or in `ripple`s, to the part L of its height: `water`, a colour of the biome, or a light (it glows) |
| `gauge at F size S of MATERIAL` | a round gauge on its front, its needle by the seed |
| `screen KIND at F wide W tall H of LIGHT` | a screen on its front, or on its slope: `text` (lines), a `trace`, a `grid` that rule 30 draws |
| `keys rows N at F of LIGHT` | rows of keys (1 to 4) on its front or its slope, a few lit |
| `bank rows N rule R at F wide W of LIGHT` | a bank of small lights in N rows (2 to 16), scrolled by the automaton R in the loop |
| `ladder wide W of MATERIAL` | a ladder up its front |
| `rail tall H posts N of MATERIAL` | a railing round its top, of N posts (3 to 16) |
| `plant NAME individual I` | a plant that grows in it, drawn as the plants are (see Plants as records): a built-in species, one of the files given, or `generated-N`; I (0 to 7) is which of its eight |
| `made KIND CHOICE N ... of MATERIAL` | it is that hand-made kind, opened: in the record's material, its paints and the light of a `glow` line after it; its choices by their number in the kind's list (1 the first; left out, as each object's seed chooses) |
| `machine KIND ...` | the grammar of a `made machine`: `volumes box B upright U lying L` (how often its body is a box, an upright drum, a drum that lies, each 0 to 10); `tops none N dome D cone C hopper H housing O stack S dish I wheel W` (what stands on it, each 0 to 10); `shape mirror M tall T wide W deep D sides S plinth P` (how often it is its own mirror image, its proportions: tall 0.5 to 2, wide and deep 0.4 to 1; how often it has volumes on its sides and a plinth); `faces rule N cell C free` (the automaton that lays out the cells of its faces, cells of 0.125 to 0.5 m); `lights count N core P of LIGHT` (0 to 6 lights on its faces, how often a core glows); `pipes count N` (0 to 4); `turns wheel P fan P` (how often a wheel turns on it, a fan in its face) |

| part | forms | keys (metres, or parts of the whole) | what it is |
| --- | --- | --- | --- |
| `block` | | `wide`, `deep` (0: as deep as wide), `tall` | a box |
| `slab` | `square`, `round` | `wide`, `deep`, `tall` | a thin wide box or disc: a lid, a brim, a step |
| `drum` | | `wide`, `tall`, `hollow` | an upright cylinder; hollow: open above, the part of its width that is its mouth |
| `turned` | | `wide`, `tall`, `foot`, `belly`, `neck`, `lip`, `waist`, `shoulder`, `hollow` | a solid of revolution: its foot and its neck as parts of its widest, how high its belly is, how far its lip flares out again, a waist, how sloping its shoulder is. The urn, the vase, the bottle, the bell, the bead and the boulder are values of this one curve |
| `taper` | `cone`, `pyramid` | `wide`, `deep`, `top`, `tall`, `hollow` | the frustum of a cone or of a pyramid; `top` is its width above, and wider than below it is a hopper |
| `cap` | `dome`, `cone`, `pyramid`, `finial`, `vault` | `wide`, `deep`, `tall`, `beads` (1 to 5) | what closes a stack: a dome, a cone, a pyramid, a finial of turned beads, a vault (the lid of a chest) |
| `post` | `round`, `square` | `wide` (to 0.6), `tall` | a thin rod or a square post |
| `legs` | `splay`, `trestle` | `count` (2 to 6), `wide`, `top`, `tall`, `thick` | rods that lean from `wide` apart at their feet to `top` apart above; or a trestle |
| `cage` | `round`, `square` | `wide`, `tall`, `bars` (0 to 12), `thick` | thin rods round a middle that is empty, or glows (`glow pane`); it turns, if it moves |
| `frame` | `beam`, `arch` | `wide`, `tall`, `thick` | two posts and a beam or an arch across; what hangs after it hangs from its middle |
| `ring` | | `wide`, `thick`, `deep` | a ring that stands upright and faces the south |
| `board` | | `wide`, `tall`, `deep` | a flat panel that faces the south and shows a mark |
| `banner` | `straight`, `points`, `waves` | `wide`, `tall` | cloth that hangs in folds, its lower edge straight or cut in points or in waves; it waves, if it moves |
| `wheel` | `spoked`, `solid`, `vanes` | `wide`, `thick`, `deep`, `spokes` (2 to 12), `flat` (0 or 1), `hub` | a wheel that stands facing the south (a cart's, a mill's) or lies (`flat 1`): spoked, solid (of planks), or of vanes |
| `basin` | `round`, `square` | `wide`, `deep`, `tall`, `rim` | a wide open vessel with a rim: what a `liquid` fills |
| `lying` | `drum`, `barrel`, `capsule` | `wide` (its length), `tall` (across) | a drum that lies east and west: a boiler's, an engine's cylinder, a log, a barrel |
| `horn` | `curve`, `spiral` | `wide`, `tall` (its length, to 5), `bend` (0 to 1), `way` (-1 west, 1 east) | a horn that tapers from its foot to a point as it curves, or coils round like a ram's; ridged |
| `tusk` | | `wide`, `tall`, `bend` (0 to 0.6), `way` | a slender bent cone |
| `bone` | `standing`, `lying` | `wide`, `tall` (its length, to 4) | a shaft with knobbed ends |
| `shell` | `spiral`, `fan`, `cone` | `wide`, `tall`, `turns` (1 to 5), `ribs` (3 to 16) | a spiral that grows as it turns, a ribbed fan, a cone |
| `crystal` | `prism`, `cluster`, `shard` | `wide`, `tall`, `facets` (3 to 8), `lean` (-0.5 to 0.5), `count` (1 to 7) | flat facets that come to a point: one, a cluster round a great one, a shard that leans; `glow whole` lights it from within |
| `coil` | `helix`, `spiral` | `wide`, `tall`, `turns` (1 to 16), `thick` | wire round an upright axis, or a flat spiral that faces the south (as many turns as a pixel of air can part, at 16 pixels fewer) |
| `net` | `grid`, `web` | `wide`, `tall`, `cell`, `thick` | cords in a grid, or a web of threads, open between them |
| `sail` | `square`, `triangle` | `wide`, `tall`, `belly` (0 to 0.5) | a sail of cloth that bellies |
| `awning` | `flat`, `peaked` | `wide`, `deep`, `tall`, `slope` | a roof of cloth on four poles, striped in its paints: a stall, a canopy |
| `plate` | `round`, `oval`, `shield`, `mask`, `square` | `wide`, `tall`, `deep` | a plate that faces the south; a mask has its eyes and mouth cut through it; a pattern on it lays a print, a mask's face |
| `pile` | `balls`, `bricks`, `sacks`, `logs`, `stones`, `crates` | `wide`, `deep`, `tall`, `size` (0.04 to 0.8), `lay` (0 or 1) | small things heaped: laid by a sandpile that topples (lay 0) or grown cell by cell (lay 1) |
| `flame` | | `wide`, `tall` | a flame that stands, of a light: it flickers in the loop |
| `spark` | | `wide`, `points` (4 to 8) | a star of light that twinkles |
| `orb` | | `wide` | a ball: of stone, of metal, of glass that glows (`glow whole`) |
| `dish` | | `wide`, `deep`, `tilt` (0 to 1) | a dish open to the sky, tilted toward the south, on its feed |
| `desk` | | `wide`, `deep`, `tall`, `back` | a desk whose top slopes up to its back: what is on its slope (a screen, keys, a bank, a gauge) is drawn there |

Every key has a range (a `wide` 0.02 to 3, a `tall` up to 5, a `deep` up to
6, and so on); a form, and any key at its usual value, may be left out;
`tilegen craft --print NAME` writes a record in full, and a refusal lists the
keys of a line with their ranges. The materials are `boards`, `staves`,
`wicker` (a weave), `clay` (smooth, with a band of sheen), `stone`, `masonry`
(in courses), `iron`, `plates` (of iron, riveted along their seams),
`copper`, `brass`, `glass` and `cloth` (in folds, that move when it waves);
`paint` and `trim` are the thing's two paints, and a paint may be named
itself (`of black`). A part may also take a colour of the biome:
`plaster`, `brick` (in courses), `slate`, `thatch`, `leaf`, `bloom`, `moss`,
`snow`, `ice`, `tin`, `rust`, `verdigris`, `soot`, `hull`, `hazard`, `sack`
(a weave), `sky`, `steel`, `bone` and `water`, each in its ramp of the biome
at hand. Glass shows what is drawn behind it, a tone lighter; its rim and its
highlight stay glass, and it glows at dusk if the record says so. Weather,
frost, dusk, the shadow (two tones), the outline and the keep-out of the
detail layer are those of the hand-made kinds.

An elementary automaton starts from the bits of `start`, laid from the
middle of its row outward to both sides, so that the row is its own mirror
image and stays so under a rule that treats left and right alike (90, 150);
with `free` they are laid from the west on, and any of the 256 rules may be
used either way. A row with every cell alive or none says nothing: the start
is then one cell, and such a generation is followed by the start again, so
that no frieze dies out or fills its field. A field of a life-like or cyclic
automaton is run from a start that the bits of `start` seed, mirrored east
and west unless `free`, and is never empty and never full. Automata decide
layouts as well: where the members of a group of `cells` stand, how a pile
is laid, which cells of a panel open.

**Nothing is refused for taste.** Any part may stand on any other, of any
material, as wide and as tall as its keys allow; a thing may be lopsided,
may have twelve lights, a closed ring, a head ten times as wide as its post.
A record is refused, with its line and the reason, for a word that there is
not, a value out of its range, a thing taller than the highest a map can
place (5 m), and for the **hard limits**, which are measured on what is
drawn at 16, 24 and 32 pixels (in every frame, if it moves):

* it draws something, and its foot stands on its ground;
* it stays within the reach a map allows an object (160 pixels at 32), and
  its shadow within the reach of buildings;
* a part that neither `floats` nor hangs touches what carries it (what
  stands on a horn, a tusk or a crystal stands on its point).

Nothing is too thin: what would be thinner than a pixel is drawn a pixel
wide. A part that floats keeps two pixels of air at the least, and paint of
the colour of what it is painted on (red on clay, straw on wicker, black on
iron) is cut into the part instead, two tones darker, so that a band or a
frieze shows whatever the paints are. The reach of a thing follows from its
height: 96 pixels at 32 for what stands up to some three and a half metres,
more in steps of 16 for what is taller, 160 at the most.

The built-in things, each a record that `tilegen craft --print` writes out
(between them they use every kind of line):

| role | things |
| --- | --- |
| containers | `urn`, `tall jar`, `chest` (a vaulted lid, panels, studs, rings), `basket` (a weave by rule 60), `tub`, `jar stand` (three in a row), `cupboard` (on a trestle, with hatches), `nautilus` (a spiral shell on a stand), `scallop pair` (a stack on the top of another), `cauldron` (steaming, on legs), `goods heap` (a pile of sacks), `amphora rack` (amphorae hung along a beam), `strange pot` (a plant of the generator in a pot of a cyclic pattern), `net rack` |
| lights | `brazier`, `crook lamp`, `lantern gate`, `glow stone`, `light pillar`, `beacon`, `specimen jar` (an orb held in glass with a liquid), `crystal cage`, `candelabrum` (a fork of three), `lantern string` (lanterns along a rope between two posts), `torch post` (a curl and a hook), `hall tree` (an arm that bends twice and branches of every kind) |
| markers | `milestone`, `stele`, `totem`, `cairn`, `banner pole`, `hanging sign`, `ram skull` (two horns that coil apart), `mask post` (a mask in a life pattern), `prayer flags` (flags on a rope), `signpost`, `web gate` (tusks with a web between them and a spark), `wind wheel` (vanes that turn), `spiral of stones`, `cell posts` (where an automaton's cells live), `shield wall` (relief and cyclic patterns, a claw, a branch that bends), `marker stone` (a glyph on its front and its top, a ring that bobs), `chain posts` |
| monuments | `obelisk`, `forms`, `standing ring`, `hover stone`, `leaning stack`, `well`, `bell arch`, `stone circle`, `fountain` (water that pours into a basin, rings running out), `kiln` (smoke), `boulder door` (three tiles), `great wheel` (it turns), `orrery` (rings and orbs that turn), `crystal spire`, `tree of lights` (forks of forks), `bone arch` (a mask hangs from it), `pillar grid` (a grid of nine), `bell frame` (a bell that swings; it leans) |
| machinery | `brass engine` (a flywheel that turns, steam), `windmill`, `waterwheel`, `made machine` (the hand-made machine in a grammar of its own) |
| vessels | `copper still`, `steam boiler`, `cistern` (a ladder, a rail, a liquid of amber, a drip), `made boiler` |
| instruments | `dish mast`, `arc coil` (arcs from its top), `console desk`, `sun disc` (a screen with a trace), `signal desk` |
| carts | `hand cart`, `market stall` (goods under an awning), `sledge` |

![Every part in each of its forms, every limb, layout, dress, material and motion](docs/tiles/craft_parts.png)

`tilegen craft --parts` draws the kit one by one, from the records of
`craft_reference()`: every part in each of its forms, every limb, layout,
dress and material, at 32 pixels by day and at 16 at dusk, and every motion
as a strip of its eight frames; `craft_motions.gif` (and `.png`, an animated
PNG) has the motions in their loop, at 32 pixels and at 16 (`_t16`).

#### A craft

```
define craft shell and horn
note things of bone and plaster: spiral shells, horns that curl apart, tusks for posts; friezes cut in and standing out, curls and hooks
materials bone 5 plaster 3 clay 1
parts turned 2 horn 5 tusk 3 bone 3 shell 6 orb 1
feet none 3 plinth 1
caps none 2 orb 1 finial 1
containers nest 3 pot 1 amphora 2 jar 1
lights torch 3 orb 2 candles 1
markers horns 4 bones 3 mask 1
monuments arch 2 head 2 tree 1
machinery mill 1 made 1
vessels kettle 2 still 1
instruments orrery 2 dial 1
carts sledge 2 litter 1
glows amber 2 lamp 1
arms none 2 curl 4 crook 2
tips none 1 hook 3 claw 2 knob 1
layouts ring 2 spiral 3
forks none 1 row 3
joins arch 3 chain 1
motions none 3 swing 1 flicker 1
patterns cyclic 2 rule 1
panels none 1
lugs handle 2 ring 1
curve foot 0.4 belly 0.5 neck 0.35 lip 0.3 waist 0.2 shoulder 0.4
slender 0.55
size 0.55
stack 1 3
bands 1 4
groups 1 5
lamps 1 3
studs 0.3
pattern 0.5
frieze 105 on container marker monument
off lean 0.1 aside 0.2 floats 0
limbs branch 0.3 tip 0.8 along 0.2
surface relief 0.7 faces 0.4
habits potted 0.3 stacks 0.3 moving 0.4
paints ochre black
end
```

Every line may be left out. A line of weights names what the craft takes,
each with how often it takes it (0 to 100); what it does not name it does
not take.

| line | what it says |
| --- | --- |
| `materials` | what its things are made of: the twelve materials, the colours of the biome, `paint` and `trim` |
| `parts` | the kinds of part of its stacks (any of the 32) |
| `feet` | what its things stand on: `none`, `plinth`, `steps`, `legs`, `trestle`, `drum`, `wheels` |
| `caps` | what closes them above: `none`, `lid`, `dome`, `cone`, `pyramid`, `finial`, `vault`, `crystal`, `orb`, `flame` |
| `containers` | `jar`, `stand`, `pile`, `hung`, `tub`, `crate`, `barrel`, `goods`, `basin`, `chest`, `amphora`, `cauldron`, `rack` (vessels hung along a beam), `pot` (with a plant), `nest` (a basin that holds), `shelf`, `made` (the hand-made crate, barrel or goods in the craft's way) |
| `lights` | `fire`, `cage`, `slot`, `band`, `glass`, `pane`, `orb`, `crystal`, `candles` (a fork), `chandelier`, `torch`, `string` (lights along a rope), `lamp`, `beacon`, `made` |
| `markers` | `board`, `banner`, `glyph`, `frieze`, `bare`, `flags`, `mask`, `wheel`, `signpost`, `bones`, `shrine` (under an awning), `horns`, `sign` (on two posts), `made` |
| `monuments` | `spire`, `forms`, `ring`, `hover`, `henge`, `head`, `gate`, `urn`, `fountain`, `kiln`, `boulder`, `colossus`, `arch`, `orrery`, `tree` |
| `machinery` | `grammar` (the made machine in the craft's grammar), `engine`, `mill`, `press`, `pump`, `crane`, `loom`, `drill`, `made` (the machine or the engine) |
| `vessels` | `boiler`, `tank`, `vat`, `still`, `cistern`, `kettle`, `made` (the boiler or the tank) |
| `instruments` | `console`, `rack`, `antenna`, `coil`, `orrery`, `dial`, `lens`, `beacon`, `made` (the console, rack, antenna or coil) |
| `carts` | `cart`, `stall`, `barrow`, `wagon`, `sledge`, `litter` |
| `glows` | the colours of its lights |
| `arms`, `tips` | the arms its things hold out (`none` and the five kinds) and what they end in (`none` and the five tips) |
| `layouts`, `forks`, `joins` | how its groups stand (the six layouts), how its stacks fork (`none`, `row`, `ring`), what joins them (`none` and the seven joins) |
| `motions` | what moves: `none` and the eleven motions |
| `liquids` | what its basins and vessels hold: `water`, a colour, a light |
| `patterns` | its automata: `rule` (elementary), `life`, `cyclic` |
| `plants` | the plants it pots, by name (a species with its spaces as `_`, or `generated-N`) |
| `panels`, `lugs` | the fronts of its blocks (`none` and the six panels), what its things are held by (`none`, `lug`, `handle`, `ring`) |
| `volumes`, `tops` | the bodies of its made machines (`box`, `upright`, `lying`) and what stands on them (`none`, `dome`, `cone`, `hopper`, `housing`, `stack`, `dish`, `wheel`) |
| `catalogue ROLE N ...` | how many things of each role its catalogue holds (0 to 8 each; 3 containers, 2 lights, 2 markers, 1 monument, 3 machinery, 2 vessels, 4 instruments and 1 cart if it says nothing) |
| `curve foot F belly B neck N lip L waist W shoulder S` | the curve of what it turns (the keys of a turned part); each thing changes it a little |
| `slender X` | 0 squat and as broad as its ground, 1 thin as a needle |
| `size X` | 0 small, 1 as large as a map can place (and on grounds of up to three tiles by three) |
| `stack A B` | the parts of a stack, from so many to so many (1 to 9) |
| `bands A B`, `groups A B`, `lamps A B` | the bands of a thing (0 to 6), how many of a stack stand together (1 to 12), the lights of a light (1 to 7) |
| `studs P`, `hollow P`, `pattern P`, `lit P` | how often (0 never, 1 always) a part has a row of studs, a round part is open above, a part has a pattern all over, a thing that is no light glows as well |
| `frieze N free on ROLES` | the automaton of its friezes, glyphs and patterns, `free` if they do not start from a mirror image, and the roles whose things have a frieze |
| `off lean X aside P floats P` | how far its stacks lean, how often a part steps aside or toward the front, how often one floats (each 0 to 1) |
| `limbs branch P tip P along P` | how often an arm branches, ends in a tip, carries more along its length |
| `surface relief P faces P` | how often a frieze, a pattern or a mark stands out or is cut in, and goes over the top |
| `habits potted P stacks P moving P` | how often a hollow part has a plant, a thing has a second stack, a thing moves |
| `machine mirror P tall T wide W deep D sides P plinth P lights N pipes N turns P` | the grammar of its made machines: how often mirrored, their proportions (tall 0.5 to 2, wide and deep 0.4 to 1), how often they take volumes on their sides and a plinth, their lights (0 to 6) and pipes (0 to 4), how often what is on them turns |
| `faces RULE free` | the automaton that lays out the faces of its machines (0 to 255), mirrored unless `free` |
| `paints A B` | its paint and its trim |

`catalogue(craft, seed)` makes the craft's things for a seed, so many of
each role as the craft says, each a record with a name
(`turned clay container 1`) and a note in words, which
`tilegen craft --print NAME` writes out, ready to change and to keep under a
name of one's own. A thing takes its ground, its build, its kinds of part,
its feet and caps by the craft's weights, its sizes by how slender and how
large the craft builds, its dress, limbs, joins and motions by the craft's
lines; then what its role asks for: a light glows, a marker shows a mark.
Now and then, whatever its role, it takes anything of the whole space: a
part held in another, a dress of any kind, a group of its like, a shelter
over it. The things of one role start from different builds, kinds of part
and grounds, so that they differ in build and not in size alone, and all
show the family. The built-in crafts are `turned clay`, `cut stone`,
`wicker and poles`, `iron and glass`, `copper and domes`, `cloth and beads`,
`hover stones`, `shell and horn`, `wheels and carts`, `water and spouts`,
`crystal cages`, `nets and sails`, `masks and plates`, `kilns and boulders`,
`glass lights`, `potted strange plants` and `brass engines`; `plain` is the
craft of the hand-made kinds as they are, and has no catalogue.

![The built-in crafts, a row each: what each makes](docs/tiles/crafts.png)

**The thirteen hand-made kinds in a craft.** Each kind stands in a role:
crates, barrels and goods are containers (the first, second and third),
lamps lights, signs markers, machines and engines machinery, boilers and
tanks vessels, consoles, racks, antennas and coils instruments (the first to
the fourth). In a craft a kind is the thing of its catalogue of that role
and number (`kind_thing`), or, where the catalogue has none of that role,
the kind **opened** to the craft (`made_thing`): a record that says
`made KIND`, drawn by the kind's own code in the craft's materials, its
paints and its light, with the choices the record makes (`made tank high 2
roof 3 of copper`: the second height, a dome). The machine opened is drawn
by the grammar of machines (`plan_machine`) under the craft's `machine`,
`volumes`, `tops` and `faces` lines: which volumes its bodies are and how
often, whether it is mirrored, its proportions, its sides and plinth, what
stands on it (domes, cones, hoppers, housings, stacks, dishes, wheels), how
its faces are laid out (the rule, mirrored or not), its lights and core,
its pipes, and what turns on it (wheels, fans). With `plain` every kind is
as it was, to the bit.

`generated-N` is the craft that seed N makes (`generate_craft`), drawn from
the whole space of the model: one to three materials of the twelve and the
colours, two to six kinds of part of the 32, any curve, from squat to
needle-thin and from small to five metres, grounds of one tile to three by
three, stacks of one part to nine, groups of up to twelve, every limb,
layout, motion and dress, any of the 256 automata and the life-like and
cyclic ones, mirrored or not, leaning, stepping aside and floating or none
of these, and how many things of each role its catalogue holds. Every number
of a craft reaches both ends of its range. Nothing is drawn again for how it
looks, be it odd, busy, bare or lopsided. Only the hard limits are measured:
a thing that breaks one is mended (lower, narrower, a part set back on its
axis or given a slab to stand on, a plant that reaches too far given way to
a smaller one), and only if that does not help it is drawn again from a fork
of its seed. Over the seeds 1 to 200 (3381 things) every kind of part, limb,
layout, motion, material and dress occurs with every role, and every part
in each of its forms; grounds from one tile to three by three; the
commonest build of a role makes up less than a twentieth of it (at most 4.6
in a hundred). 224 things are mended for a hard limit, most of them made
narrower where a foot stood beyond the ground, and 7 are drawn again.

![The crafts of the seeds 1 to 12, and what each makes](docs/tiles/craft_generated.png)

**Leanings.** `generate_craft(seed, leanings)` leans its draws toward a
world's leanings (`tiles/leanings.hpp`: round, tall, heavy, ornate, order
and glow, each 0 to 1, and a pull), so that the things of one world belong
together. Every option of every choice has a profile, its place on the axes
it belongs to (a turned form, a drum, a dome, a cap, a wheel, a shell are
round, a block, a slab, a taper, a crystal angular; slender builds and
needles are tall; bulk, plinths and boulders heavy, posts, legs, frames,
nets and threads light; dress, friezes, studs and tips ornate; rows, rings,
grids and mirrors ordered, lean, aside and clusters wild; lights, crystals
and glass glow), and its weight is multiplied by exp(4 pull (closeness -
0.5)), where closeness is one less the mean distance of its places from the
leanings; a number is pushed toward its leaning by 0.8 pull of the way.
Nothing becomes impossible, and both ends of every range stay reachable; at
pull 0 the craft is the one without leanings, to the bit.
`tilegen craft --generate A-B --lean ROUND TALL HEAVY ORNATE ORDER GLOW PULL` takes the six leanings
(round, tall, heavy, ornate, order, glow) and the pull, seven numbers from 0
to 1; `tilegen craft --themes` draws the catalogues of four sets of
leanings far apart, three seeds each.

#### In maps and scenes

```
craft turned clay
object urn 4 7
object generated-7 light 2 9 3
object container 6 7
object light 2 12 7 seed 5
object monument 15 9
object vessel 2 20 9
```

A thing of a record is a kind of object: a map places it by its name (a
built-in thing, one of the map's own records or of the files given, a
thing of a generated craft by the name its catalogue gives it,
`generated-7 light 2`, or a hand-made kind opened to a generated craft,
`generated-7 lamp 1 by 1`), with `seed` as for the other kinds; it stands
on the ground its record says. A line
`craft NAME` names the craft of a map, one to a map. Then
`object ROLE X Y` places a thing of that role (`container`, `light`,
`marker`, `monument`, `machinery`, `vessel`, `instrument`, `cart`) from the
craft's catalogue for the map's seed (for seed N, if the craft is
`generated-N`): which one, the object's seed chooses, or a number says
(`object container 2 X Y`). With `craft plain` a container is a crate or a
barrel, a light a lamp, a marker a sign, machinery a machine or an engine, a
vessel a boiler or a tank, an instrument a console, a rack, an antenna or a
coil; it has no monuments and no carts. A map that is written out carries
the records it needs, and keeps its lines as they were said. The JSON lists
a thing with its name as its kind, its `role` and what it `takes` (`pipe`,
`conduit` or `both`, if a line runs on into it); the map for Tiled has the
role as a property. A pipe or a conduit that ends beside a thing runs on
into it if the thing takes it (`takes`, or the kind it stands in for).

The sample maps take `--craft NAME`
(`tilegen bake --scene works --craft "brass engines"`): then every hand-made
kind becomes the craft's, and every scene seen from above gets places for
every role. The craft's containers stand where crates, barrels and goods
stood, by the doors of houses and on quays; its lights where lamps stood and
along the ways; its markers where signs stood, at crossings and where a way
comes in; its monument on the largest open ground; its carts beside the
ways; in the yards of the works and the station its machinery, vessels and
instruments stand where the machines, boilers, tanks, engines, consoles,
racks, antennas and coils stood, their fronts on the same row, and the pipes
and conduits run on into what they feed. The town also has a container or
two on its quay between two lights and a monument on the court of its
square, the village a monument on its square with a light at two corners. A
thing stands only where its ground fits: a crate, a barrel, goods, a lamp, a
sign or a kind of the yards that no thing of the catalogue can stand for
gives way to the kind opened to the craft, and a door, a quay, a square or a
way where nothing of the catalogue fits is left without one. No light stands
before a door, nothing on a road or a line, and the detail layer keeps off
what a thing draws. Without a craft, and with `plain`, every scene is as it
was, to the bit. With `--map FILE`, `--craft` names the craft of the map.

![One street of the town in four crafts](docs/tiles/craft_town.png)

![The yard of the works in three crafts](docs/tiles/craft_works.png)

![The yard of the station in three crafts](docs/tiles/craft_station.png)

`tilegen craft` writes a sheet of the built-in things (and of those of the
files given) by their roles, a sheet for each craft with its catalogue at 32
pixels and at 16 shown twice as large, by day when new and when old and at
dusk, the crafts side by side, a street of the town, the village and the
yards of the works and the station in each craft, and the thirteen kinds in
six crafts. `--parts` writes the reference of the kit and the motions in
their loop; `--kinds` the thirteen kinds in six crafts; `--yards` the yards
of the works and the station in four crafts; `--themes` the catalogues of
four worlds' leanings; `--generate A-B` a contact sheet of the crafts of the
seeds A to B, a row each (with `--lean`, leaning), and says how many of their
things were mended or drawn again; `--print` writes the built-in records,
`--print NAME` a thing or a craft (a generated craft with its catalogue);
`--check FILE` reads a file of records and lists what it holds, or says
where it is wrong.
[`docs/tiles/craft_sample.txt`](docs/tiles/craft_sample.txt) is a file with
two things and a craft of one's own. In C++, `tiles/craft.hpp` has the
records (`ObjectRecord`, `CraftRecord`, `thing_lines()`, `craft_lines()`),
`draw_thing`, `thing_faults` (the hard limits), `catalogue`,
`catalogue_count`, `kind_thing`, `made_thing`, `generate_craft`,
`craft_leanings`, `craft_reference`, `register_thing` and `thing_object` (a
thing as an object that `draw_standing` draws), and what maps use
(`map_objects`, `use_craft`).

### Static sets

```sh
# every pair of the stack
./build/tilegen set --stack top --out out
# two pairs, each with two interiors
./build/tilegen set --stack village --pairs grass/cobble,cobble/planks --variants 2 --out out
# a rich set
./build/tilegen set --stack top --codes 2 --pairs sand/grass,water/sand --out out
```

![A classic set: sand and grass, dirt and grass, grass and cobble, cobble and planks](docs/tiles/classic_set.png)

Files: `<name>.png` (the sheet), `<name>.json`, for classic sets
`<name>.tsx`, and `<name>_sample.png` with `<name>_sample.json` (small maps to
check your own lookup against).

The sheet is made of **units**: rows of 16 tiles for two grounds. Tile number

    NE + 2 SE + 4 SW + 8 NW          (1 where the corner is the higher ground of the two)

of a unit has the higher ground at the corners counted in. A pair of grounds
in one variant is a **block** of units, one for every combination of codes at
the four corners, and all of those again for every frame:

    combination = ((code NW * codes + code NE) * codes + code SW) * codes + code SE
    unit        = block.unit + (frame % block.frames) * codes^4 + combination
    column      = 16 * (unit % span) + number
    row         = unit / span                 (whole numbers)

The JSON lists the blocks (`low`, `high`, `variant`, `unit`, `frames`) and has
`tile`, `columns`, `rows`, `span`, `codes`, `variants`, `frame_ms`, the names
of the grounds and how many frames each ground has. A tile of one ground
alone is number 0 or 15 of any block with that ground. `set_cell()` in
`cpp/tests/verify/check_tiles.py` is the lookup in about 20 lines of Python.

* **Classic sets** (`--codes 1`, the default) have one unit per pair and
  frame. The `.tsx` holds a terrain set named "grounds" with one colour per
  ground, and the animations: open it in [Tiled](https://www.mapeditor.org/)
  and paint with the terrain brush.
* **Rich sets** (`--codes 2` or `3`) have `codes^4` units per pair and frame:
  256 tiles for a pair with two codes. Your game gives every corner of its
  map a code (a hash of the corner's position will do) and a variant per
  tile, and looks the tile up. `tilegen` stops at 16384 tiles in a set, so
  name the pairs you need.
* `--variants N` adds blocks with other interiors (1 to 4).
* A static set has tiles for two grounds. Where three or four grounds meet
  in one tile, bake the map.

### Baked maps

A map is a text file. Each character is a corner of the tiles, so a map of
10 x 7 tiles has 8 rows of 11 characters:

```
# A pond with a sandy shore, a path and a corner of cobbles, on grass.
view top
biome temperate
seed 3
weather 1
layer top
44444444444
44422224444
44221122444
42211112244
42211112234
44222222334
44443333355
44443344555
```

`view` is `top` or `side`. `layer` names a stack, and its rows follow: a
digit is the number of a ground in that stack, a dot is ground 0. A side view
can have several layers of one size, drawn in the order given. Other keys:
`style` (`classic`, the number of a seed, or a mix such as `mix lush:0.6
tidy:0.4`), `details` (how much of the detail layer: 0 for none, 1 as tuned)
and `codes`. A map may also hold `define ... end` blocks: biomes and
archetypes of its own (see [Biomes and archetypes of your
own](#biomes-and-archetypes-of-your-own)), which it carries when it is
written, with any it uses from a file given with `--archetypes`. On the
command line `--biome`, `--seed`, `--weather`, `--codes`, `--style` and
`--details` go before what the file says. A top-down map can also list
buildings and objects (see Buildings and Objects and machines, above), and
have lines and poles (see Lines).
`tilegen bake --scene NAME` bakes a sample map (`coast`, `raised`, `village`,
`badlands`, `woods`, `maze`, `town`, `walled`, `winter`, `works`, `station`,
`mine`, `side`, `cave`) and writes it as text too, as a starting point.

![A baked map, the sheet of its tiles and the sheet of its things](docs/tiles/baked.png)

`tilegen bake` chooses the codes (so that coasts wind), makes the tiles and
scatters the things. For a map named `pond` it writes:

| file | what |
| --- | --- |
| `pond.json` | the tables (below) |
| `pond_<layer>.png` | per layer: every tile the map needs, once; then the other frames of the tiles that move |
| `pond_<layer>.tsx` | that sheet as a tileset for Tiled, with the animations |
| `pond_things.png` | the things the map uses, each once |
| `pond_map.png` | the whole map, frame 0 |
| `pond_anim.png` | the loop as an animated PNG, if anything moves |
| `pond_sky.png` | a side view over the sky of its biome |
| `pond.tmx`, `pond_things_layer.png` | the map for Tiled: the layers of tiles, all the things as one picture layer, and the objects (if any) as an object group |

To draw the map from the JSON:

```
for each layer n = 0, 1, ... in order:
    for each place (i, j):
        k = layer.map[j * width + i]
        if k = -1: go on with the next place               # nothing to draw
        entry  = layer.tiles[k]
        cell   = entry.cells[frame % length(entry.cells)]
        column = cell % layer.columns
        row    = cell / layer.columns                      # whole numbers
        draw the tile in that column and row of layer.image at (i * tile, j * tile)
    if things.after_layer = n:
        for each [thing, x, y] in things.placed:           # in this order
            kind = things.kinds[thing]
            draw the rectangle (kind.x, kind.y, kind.w, kind.h) of things.image
                at (x - kind.foot_x, y - kind.foot_y)
```

A tile that shows nothing (the open air of a side view) is not on the sheet:
its places hold -1 in the table and no tile in the Tiled map. The things are
listed in drawing order: what lies flat first, then what stands, from the
back of the map to the front. To put a character among them, draw it before
the first standing thing whose foot is lower on the screen. Every kind of
thing has its name (`kind`: `boulder`, `tuft` and so on; a plant has the name
of its species, `tree`, `bush`, `parasol`, `generated-17`), so
a game can let trees and boulders block the way at their feet. Each tile
also lists the `grounds` and `codes` at its corners (NW, NE, SW, SE), for a
game that wants to know what is walked on. Every layer says its `kind`:
`ground`; `lines` for a line, whose tiles list their `mask`, `variant` and
`pattern` (see Lines); `standing` for the buildings and objects cut into
tiles, and `poles` for the poles, whose tiles list their `cells` alone; the
`buildings` of the map follow the layers, then its `objects`, then its
`poles` (the points of each path and where its poles stand).

### Use from C++

The library is the CMake target `spritetiles`; `spritegen/tiles.hpp` includes
all of it.

```cpp
#include "spritegen/png.hpp"
#include "spritegen/tiles.hpp"

using namespace spritegen;
using namespace spritegen::tiles;

int main() {
    // Tiles on demand. A map says which ground lies at every corner of its tiles.
    const Staging staging;                // 32-pixel tiles, four codes per corner
    // 0 deep water, 1 water, 2 sand, 3 dirt, 4 grass, 5 cobble, 6 planks
    const std::vector<Ground> stack = top_grounds();
    const uint64_t seed = 7;
    TileMap map(12, 8, staging, seed);    // codes and variants come from the seed
    for (int j = 0; j <= map.H; ++j)
        for (int i = 0; i <= map.W; ++i) map.at(i, j) = 4;   // grass
    for (int j = 2; j <= 6; ++j)
        for (int i = 2; i <= 8; ++i) map.at(i, j) = 2;       // sand
    for (int j = 3; j <= 5; ++j)
        for (int i = 3; i <= 7; ++i) map.at(i, j) = 1;       // water in it
    fit_codes(map, stack, staging);       // borders lean into their turns

    const Tint tint{find_biome("autumn"), seed};
    Tiler tiler(stack, staging, tint, seed);
    // One tile, frame 0. A tile is made when first asked for, then kept.
    const Image one = tiler.tile(tile_id(map, 2, 2), 0);
    Image picture = tiler.assemble(map, 0);   // the whole map from its tiles

    const DetailSet things(View::top, tint, seed);
    things.draw(picture, things.scatter(tiler.grounds(map), stack, seed));
    write_png("map.png", picture);

    // A baked map: the tiles one map needs, each once, and the tables.
    MapSpec spec;
    std::string error;
    if (!sample_map("village", seed, spec) || !check_map(spec, error)) return 1;
    const Baked baked = bake(spec);
    write_png("village_tiles.png", baked.layers[0].sheet);
    return one.width == staging.T && baked.cell(0, 0, 0) >= 0 ? 0 : 1;
}
```

`tiles/terrain.hpp` has the tiler, `tiles/details.hpp` the things,
`tiles/sheets.hpp` static sets (`StaticSet`), baked maps (`bake`), the text
format (`read_map`, `write_map`) and the writers of the JSON and Tiled files,
`tiles/archetypes.hpp` biomes and archetypes as records (`read_records`,
`register_biome`, `mix_style`).
The same seed, biome and map give the same pixels from a gcc and a clang
build (the golden table checks it): the engine uses whole numbers and its
own math functions where rounding could differ between machines.

### How the tiles are made

Four rules hold for every material:

1. **Automata decide the layout; fixed drawing rules render it.** The raw
   output of an automaton is never shown as texture. It says where a stone
   lies or where a tone changes, and a drawing rule draws the stone.
2. **Three scales**: large masses of tone, elements of medium size (stones,
   boards, tufts), small accents.
3. **Banded, not blended**: planes of one tone with rims, shadows in two
   steps, no smooth gradients.
4. **Calm tiles dominate**; busy features are sparse.

| automaton | in Wolfram's or the usual notation | what it lays out |
| --- | --- | --- |
| majority rules | Vote B5678/S45678, Anneal B4678/S35678 | masses of tone and drifts in every natural ground; stains of weather on built ones; the marks of the trowel on concrete, where rust and grime gather; on houses, masses of tone, patches of older shingles, moss, fallen plaster, and snow swept off roofs |
| activator and inhibitor | Young's automaton (two radii) | the swell of water and its lines of light, ripples in sand, lenses in soil, clumps of turf, dye batches of rugs |
| growth race | Eden growth from many seeds | cobbles, boulders, plates of cracked earth, the crust of lava |
| probabilistic, one-dimensional | streaks | the grain of every board, single straws in thatch |
| elementary, chaotic | rule 30 | thatch: the frayed lower edge of every bundle; the icicles under a snowy eave |
| elementary, symmetric | rules 90 and 150 from a start that is its own mirror image | which places of a front have windows, which are lit at dusk, which way the braces of a timber frame lean: every front symmetric about its door |
| elementary and three-colour totalistic | rules 90, 150, 126; codes 420, 1038, 177, 912 | the borders and fields of rugs |
| cyclic | a cyclic automaton, one frame per state | the glow of lava; the puffs of smoke from a chimney: the waves of a settled automaton, carried up two pixels a frame |
| Eden growth | from one seed | moss on boulders; which places of a crown carry a leaf cluster (a growth race then shares the clusters out among boughs) |
| diffusion-limited aggregation | particles that drift down and stick | wild limbs: those of the bare tree, and of every plant whose record says `arms wild` |
| Life-like, growing | Coral B3/S45678 | the patches of moss on the floor of a forest |
| Life-like, maze | Mazectric B3/S1234 | the hedges of the sample maze (a search then cuts the fewest hedges that join every walk to the gate); the cables under a grating |
| Life-like, parity | Replicator B1357/S1357; its kin on four neighbours, B13/S024V | the figures of glazed tiles: run from one cell or a few on a small table, they leave figures with every symmetry of the square |
| Life-like, Diamoeba | B35678/S5678 | the patches of rime on ice; rust on old iron and verdigris on old copper, in patches with ragged edges |
| abelian sandpile | grains dropped on the middle, or the identity of the sandpile group | the figures of the mosaic |
| elementary, additive | rule 90 (and the same sums modulo 4), read down the courses of a roof | the coloured shingles of two roofs |
| rotor-router walk | particles that turn every arrow they leave | the mounds in the snow (the heap is nearly a disc) |
| Wireworld | Silverman's automaton of circuits (empty, head, tail, conductor) | the loops of light in a deck: electrons run round them, one every eight cells |

`tilegen lab` writes labelled sheets of these and of the rules not used yet
(Life without Death, Day & Night, turmites).

Rich matching follows the corner tiles of Lagae and Dutré. The layout near
a corner of a tile depends on that corner's code alone, the layout along an
edge on the two codes at its ends, and the interior on all four codes and the
tile's variant. Whatever crosses an edge is therefore the same in both tiles
that share it.

### Checks, and what is not checked

* The tests compare every map put together from tiles with the same map
  drawn in one piece, pixel for pixel (`terrain_seams`, `side_seams` and
  others), for classic and rich matching.
* `sheets_sets`, `sheets_bake` and `sheets_text` do the same for static sets
  and baked maps: a map from the sheet and the formula, or from the baked
  tables, is the map the tiler draws, in several frames of the loop.
* The detail layer and the sample maps have rules that are checked on many
  seeds: a thing stands only on its own ground and has room, nothing stands
  where a taller thing would hide it, trees stand thick on the floor of a
  forest and never under a roof, every walk of a hedge maze can be reached
  from its gate, every part of the cave can be reached from the sky.
* `buildings_draw`, `buildings_kinds`, `buildings_bake` and the others check
  that a building draws inside its rectangle and reach, that its door is
  solid and the first of its openings, at the foot of its front where its
  plan has it, that a rampart leaves its court clear (its far side draws
  nothing there, its near side only its gatehouse and its towers), that the
  fronts of halls and modules are mirror images about their doors or their
  middles, that smoke rises two pixels a frame and comes round in eight
  frames, that a baked map with buildings is its ground with the buildings
  drawn over it, in every frame, that no thing stands on a building, and
  that a map with buildings reads back from text.
* The halls, ramparts and modules (`volumes_plans`, `volumes_draw`,
  `volumes_symmetry`, `volumes_lights`, `volumes_view`, `volumes_maps`):
  every shape, wall, roof and number of storeys on rectangles of several
  sizes keeps its volumes inside the rectangle on the ground and on the
  screen (the stack and the towers behind no higher above it than they may
  rise) and every shadow inside the reach, is laid out the same twice, and
  over the seeds every addition, every make of tower and both gatehouses
  come; two buildings of a map differ, and so do the towers of a rampart.
  Drawn at 16, 24 and 32 pixels each stays inside its rectangle and reach,
  comes out the same twice, has its choices and its plan whatever the size of
  the tiles and its openings where they are at 32, scaled, the door first,
  stands on the same tiles at every size, and keeps the things of the detail
  layer off every pixel it draws. A rampart drawn at 16 pixels is its own
  mirror image about its gate, new and old, solid pixel for pixel; a hall or
  a module that is its own mirror image has its openings mirrored about its
  door, and the front of a module drawn at 16 by day the glass of its
  windows. No front shows exactly two lit windows that are mirror images
  about the door or the middle of the front: of halls and of modules at
  dusk, in their plans and their pictures; by day no window of a module
  glows; round windows stand alone on an axis. In the view of what stands,
  the top of a hall's stack, of a module's dome and of a round tower are
  level circles that show as ellipses twice as wide as they are deep, a
  front shows as many rows as it is high, and the walk of a wall and the
  roof of a module half as many as they are deep. Maps with every new choice
  read back from text, the JSON lists their parts, the works, the walled
  town and the station baked are the maps drawn whole, and what does not fit
  is refused, the message naming the height it needs, which is enough, where
  one less is not.
* The houses (`houses_plans` and the others): every plan, shape of the main
  roof, number of storeys and of more parts, on rectangles of several sizes,
  keeps its volumes inside the rectangle on the ground and on the screen,
  overlapping only where a part joins the main block, every one under a
  roof, a wing behind showing well above the main roof, with
  one door, the first of its openings, on a front that faces the street and
  nothing between it and the street; drawn at 16, 24 and 32
  pixels it stays inside its rectangle and reach, comes out the same twice,
  and its choices do not depend on the size. Over every rectangle a house
  may have and every choice, what is not refused is laid out as it was
  settled (its plan, as many more parts), its chimney on the screen too. A `tee` or a `you` drawn at 16
  pixels is its own mirror image, solid pixel for pixel; every front has its
  windows mirrored about its middle or its door. On each slope of a roof the
  courses run along its eaves (a row of the screen on a slope that faces the
  south, a column on one that faces east or west) and meet in the hips;
  where a wing's roof runs into a main roof, the nearer surface is drawn
  whatever the order. Over 60 seeds on a rectangle, every plan comes, and
  some 50 silhouettes at 16 pixels; over 300 houses no row of windows (nor
  of dormers) shows two lit alone as a mirrored pair. Maps with plans read
  back from text,
  what does not fit is refused naming the size it needs (which is enough),
  and the town baked is the town drawn whole. In the view of what stands
  (`houses_view`) a level circle is an ellipse twice as wide as it is deep,
  the top of a box shows half as deep and its front as tall, and the shadow
  of a post ends 0.4 of its height east and 0.2 south on the screen.
* The dress of houses (`houses_fronts`, `houses_dormers`): the light of the
  fronts is the view's mirrored in the plane of a front, and a wall with a
  sill or a hood out of it, drawn as solids, is shaded pixel for pixel as the
  ray from each point toward that light says (three tones in the core, one
  in the fringe), its shadow reaching 2.5 times as far down as the thing
  stands out and as far east, nothing above it shaded. On houses of every
  wall at 16, 24 and 32 pixels, under every sill of a front and under a
  hood the first pixel of the wall is darker for that light; every window
  but a slit shows its reveal along the top and the west of its hole, in
  the wall's own stuff and in shade, never along its east side, and has a
  sill; a door shows its reveal along the top and the west of its leaf;
  stone has quoins, two storeys of stone or brick a string course, timber
  and boards a plinth; over 48 houses every head, every dress of a door and
  every cap comes, and gutters and downpipes. Dormers come one, or three and
  more, never two: in a row at one height, as far apart, about the axis of
  their front (on a house that is its own mirror image, in mirrored pairs
  about its axis), within the south slope of the main roof and inside its
  hips, their ridges under its ridge, clear of wings and towers; over 300
  houses they come on more than a third of the roofs that may take them,
  alone and in rows; at dusk a dormer's window shows its lamp just as its
  plan says, by day never.
* `solids` checks the solids in the view of what stands: a level disc shows
  exactly the pixels whose ground lies within its radius, an ellipse twice
  as wide as it is deep, and at height z the same ellipse moved up z rows; a
  band round an upright cylinder is the front half of that ellipse; the
  nearer part stays whatever the order the parts are drawn in; shadows
  follow the rule of the lines on the screen; a disc open but for a ring (a
  ring rail) keeps the light off only under its ring, and its shadow is a
  ring; a box shows half as many rows of top as it is deep and as many of
  front as it is high, in the bands of the light of the tones (up 7, west 6,
  south 4, east 3). `solids_stack` checks the stack of a hall at 16, 24 and
  32 pixels: a band of stone lies on the front half of the ellipse of its
  level circle, on the middle column lower than at its sides by as many rows
  as that ellipse is deep there, its foot follows the slope of the roof, the
  top of its crown is a whole ellipse twice as wide as it is deep (its
  outline the back half of it), and its shade falls on the roof east and
  south of it, none toward the light.
* `objects_kinds` draws every kind of object with every choice and size at
  16, 24 and 32 pixels (for the kinds of many choices and sizes, every value
  and every size at least once): it stays inside its rectangle and its
  kind's reach, stands no higher than it says, its shadow within the reach of
  buildings, stands on its ground tiles, comes out the same twice, and is as
  high and as wide in tiles at every size (its choices do not depend on the
  size). Over 2700 piles of goods, no stack of two or more stands before
  anything as high, and three crates stand only on the back row of a pile,
  with something before them. By day the
  panes of a lantern are pale and in two tones, at dusk warm; the grime of
  objects reads as moss or dirt in every biome. `objects_view` checks that
  every object is drawn in the view of what stands: at 16, 24 and 32 pixels a
  crate of side c shows c + c / 2 rows, a drum of radius r and height h shows
  h + r, a machine that is a lone box shows its front as many rows as it is
  high and its top half as many as it is deep, and every kind tells of its
  tops as ellipses half as deep as they are wide and of what faces the south
  as circles; and so for lines and trees: a wall from west to east shows its
  face as many rows as it is high and its top half as many as it is deep, the
  hand wheel lying level on a valve is an ellipse twice as wide as it is deep,
  a pipe from west to east is the cylinder of its section that the inlets of
  objects draw, and every crown of a tree shows less tall than it is wide,
  its shadow wider than deep. `objects_loop` checks that a
  lamp lit at dusk flickers in a loop of eight frames, that a boiler and an
  engine move in every world with eight different frames, frame 8 frame 0,
  the flywheel itself turning, and that what does not move (a tank, a
  machine of the works) has one frame; `objects_maps` that maps with objects (boilers,
  tanks, engines and machines among them) read back from text, that the map
  baked is the map drawn whole in every frame, that a lamp in the street
  stands in front of the house behind it, that no thing stands on an object
  or covers it and a lamp keeps less than a third of its box clear, that an
  object off the map, of a size its kind has not, of a choice it has not, or
  on the tiles of a building or of another object is refused, the message
  naming the reason; that a pipe ending beside a machine runs on into it;
  that in the town no lamp stands before a door, and in the works every
  machine of the yard is met by a pipe and none stands on the walk.
  `objects_symmetry` checks over 288 machines of every size that each is its
  own mirror image: its volumes, the cells of its faces, its pipes, its
  valve in the middle column (its wheel shown on the middle of its cell, at
  every size), and at 16 pixels every solid pixel, and that no two seeds
  make the same machine. `objects_motifs` checks every kind over
  many seeds that no two round things that would stare stand side by side at
  one height (within half the height of the taller on the screen: a top shows
  half as high as it is wide) but in a row of three, that drums side by side have plain tops,
  and that drawn, the middle of every wheel and valve has the colour of its
  spokes or its rim, not a dot of its own.
* The same suites check the plant of a station (`test_tiles_station.cpp`):
  the console, rack, antenna and coil with their sizes, refusals (an antenna
  or a coil stands on 1 x 1 or 2 x 1 tiles) and every choice, each of which
  changes the picture;
  that a machine is of the works unless its map says station, and one of the
  station has a core; that the banks of a rack are orbits of their rule on a
  ring of the width the room of a door allows, of a period of 2, 4 or 8; that
  the mast stands 4.5 to 5 m within its reach. The loops: a rack, an antenna,
  a coil and a machine of the station come round in eight frames by day and
  at dusk, each changing; the banks scroll a row a frame, in the plan and in
  the pixels at 16; the core's automaton has settled; a console and a machine
  of the works have one frame. The motifs, over many seeds and every frame:
  no row of a bank, or of a rack with all its banks, shows exactly two lit
  lights (in the plan and in the pixels at 16); a console shows one screen or
  three and more and no row of its keys two lit; an antenna one light; the
  ring of a coil no dark middle (read as an ellipse); a core is a slot or a band on the middle;
  at 16 at dusk no row of a machine of the station shows two lit marks. Machines
  of the station are their own mirror images and differ by seed. A map of
  every kind that takes lines, fed from every side, reads back and bakes as
  drawn whole; refusals name their reason and line; in the station every
  console, rack, coil and machine of the yard is met by one conduit, none on
  the decks, the pit or its walk or before a door. Every end of a pipe or a
  conduit that runs on into an object, in the works, the station and that
  map at every size, meets it exactly: the line's pixel at the edge of its
  tile, the object's just across it; along the edge, across from every pixel
  of the line's body something solid (the inlet, or the object where it
  stands before the inlet), the inlet's body nowhere else, and its shadow
  within the line's. A puff of steam behind a stack is hidden where the
  stack is nearer, one before it is not.
* `lines_reach` checks the rule of lines (see Lines) piece by piece, for
  every kind, design and size, two styles, three worlds, two weathers, every
  frame, and every fitting and pattern: a node draws inside its tile as far
  from its edges as the anti-aliasing reaches, a run inside the two tiles of
  its edge, and their shadows inside those tiles. `lines_seams` puts maps of lines at random
  together from their tiles and compares them with the lines drawn whole,
  pixel for pixel, for every kind and design, at every size, in three styles,
  four worlds and every weather, in the view of what stands and in the first
  view, in every frame (over 5000 maps), and checks that a static set's cells
  are the drawer's tiles. `lines_shapes` checks that every mask draws,
  that the 16 shapes and the fittings differ and that an end draws a proper
  end; `lines_fittings` the automaton; `lines_text`, `lines_bake`,
  `lines_poles` and `lines_scenes` the map text with lines and poles (errors
  name their line), that a baked map with lines, buildings and poles is the
  map drawn whole, the files, and the sample maps with lines;
  `lines_patterns` that a long straight wall shows several patterns each way,
  that every pattern differs from the plain tile, and that at 16 pixels
  every two patterns differ in enough pixels of markedly other lightness.
* `archetypes_format` reads the built-in records (nine biomes, ten
  archetypes, five axes, in their order), writes and reads again the
  built-in ones, the sample and a record with every field set (every number
  back to the bit), refuses forty-one broken texts each on its line, and checks
  `like` and where a stuff turns from. `archetypes_mix` checks that a mix of
  one archetype has its turns, that the order of the parts does not matter,
  that halves blend in logarithms, that bad weights and names are refused,
  that the families of things stay calm in all 180 mixes of two archetypes
  at weights 1 and 2, and that every ramp of fourteen strong mixes runs from
  dark to light in every biome. `archetypes_custom` draws a biome of one's
  own (violet grass is violet; what it leaves alone is its world's to the
  bit), checks the rules of names in files and maps, draws two maps with two
  biomes of one name each in its own, reads maps with records and mixes back
  from text, bakes one, and checks the sample's grounds and flowers.
* `archetypes_rules` checks that the nine built-in biomes and the three of
  the sample pass every rule of legibility in the classic style and in the
  styles of the seeds 1 to 10, every rule with a margin, and that each rule
  catches what it is for on a record made to break it: grass and earth of
  one colour, flowers duller than the grass or of its colour, a shadow
  lighter than its ground, garish grass, crowns that melt into the lawn, a
  flat ramp, a ramp turned over, a biome full of things; the failure names
  the rule and the stuffs. `archetypes_generated` checks that a seed always
  makes the same record, the same with every compiler (the text of twelve
  records against a hash), that a record printed and read back draws the
  same, that over 300 seeds every rule holds in the classic style and in the
  seed's own, that every scheme comes and the grass covers the circle of
  hues, that the tiles of 20 generated biomes fit together at 16, 24 and 32
  pixels, that `generated-N` as a biome and as an archetype in maps reads
  back and draws the same, that the generator's names are refused for
  records of one's own, and the table of where each stuff lies against the
  materials. `archetypes_loose` checks that freedom 0 draws as today to the
  bit (the inks of 40 seeds in every built-in biome), that the rules hold at
  freedom 0.25, 0.5, 0.75 and 1 for 100 seeds in every built-in biome (in
  the classic style and in the loose one), that the knobs stay within the
  widened ranges, that the look moves further from freedom 0 the looser it
  is, and that maps with freedom read back, bake to the map drawn whole, and
  say their freedom in the JSON.
* Plants as records. `flora_records` reads the 74 built-in species from
  their text, writes each and reads it again (the same record, which draws
  the same), checks that the note before them explains every line, `like`,
  what lies at the ends of what a record can say (closed rings, lone pairs,
  bare skeletons, a tangle, arms that run down, nine stems, three parts; no
  stem with 24 spikes and 24 caps at its foot, a floating cloud, an orb
  that floats off its stem, a chain of 24 beads on twelve fins, a fork of
  pads, a hollow tower of sixteen drums on sixteen stilts, a twisted
  ribbon: all of them plants), 56 broken texts each refused on its line with
  its reason, three plants too large or with too many parts set to the
  largest as they are read (their proportions kept), 120 records crossed
  line by line from two built-in species that all read and draw, the
  generator's names, and that a biome grows plants, carries those of one's
  own and reads back; and that every value of every new line occurs among
  the built-in species. `flora_whole` draws every species and
  individual at 16, 24 and 32 pixels, in both views and all its dresses
  (7344 pictures): one piece that includes its foot (or, for what floats,
  held to it), the foot on the lowest rows of what is drawn, a clear pixel
  around, the same twice and another for another seed, one size in tiles at
  every tile size within a quarter of a tile, the shadow no further than the
  height allows and none from the side, no limb thinner than a pixel and
  none lost, flat tones, as many masses and tiers at 16 pixels as at 32,
  within one (species with wild limbs apart, which are grown on the
  pixels), and pixels of its own for every line of what it bears.
  `flora_parts` draws the kit (285 cases, 2325 pictures): every kind of part
  at every place, every kind in every form and every colour, every section,
  run and top, every foot, every mark on a body, a part and a mass, on tiles
  of 16, 24 and 32 pixels, top-down and from the side, on bare ground, grass
  and snow: something of its own shows (pixels that are the part's, the
  body's, the foot's or the mark's), with a clear pixel around, the same
  twice. `flora_kinds` tells the species apart by a measure of outlines (how
  full the 8 by 8 cells of its box are, the size of the box, the open sky
  that the ink encloses, the share of bark): for each of the 2701 pairs of
  species, two individuals of one are nearer than individuals of the two;
  the tangle, which has no order, is known by being less like itself than
  any other species is. `flora_maps` checks that maps with `grows` and with
  `define plant` read back from their text and draw the same, that the
  baked map is the map drawn whole, that the plants of the biome stand on
  the map and no others, each only on the grounds of its record and drawn
  for the ground it stands on, top-down and from the side, that a larger
  share gives more of a plant, that nothing of the detail layer lies on a
  pixel a building or an object keeps clear, that every built-in species
  stands on a map of a biome that grows it, and that most of them (64 of 74)
  stand together in one biome that grows them all. `flora_stand` grows
  twenty species that want the same of the ground (the four known kinds
  among them, broad and narrow, trees and shrubs) and checks on the woods of
  three seeds, the list in both orders, that each stands at least a third
  and at most three times as often as its share says, and that a share of
  three gives two to five times as many. `flora_generated` checks for the
  seeds 1 to 400 that a seed always makes the same record, that every
  individual is one piece on its foot inside the largest size with no limb
  lost (on other individuals than the generator looked at), that a record
  printed and read back draws the same, that hardly any is drawn again (one
  is) and only for what is broken, and that the space is covered: every
  value of every setting, every colour of a body, a part, a mark and fruit,
  every kind of part at every place and in every form, plants without a
  stem, floating plants and parts, strict order to tangles and the ends of
  the ranges all occur, and no combination of a body, a way of branching
  and a first part takes more than a twentieth. Of the leanings it checks
  that at pull 0 the records are those without leanings over the seeds 1 to
  200, whatever the leanings say; that at pull 0.8 the species of one set
  are nearer to each other than to those of a set far from it, and nearer
  than species without leanings are (on their settings: the share of the
  choices on which two records differ, and how far apart their numbers lie
  in their ranges); and that at pull 1 both ends of every range still occur.
  Each of these suites was seen to fail on a small bug put in on purpose.
* `golden_tiles` holds hashes of the inks of every biome (the sample's too,
  a mix's, five generated biomes' and six loose looks'), of the sample maps,
  the things, the plants (each built-in species, three from seeds, the woods
  baked in the sample's biome), the lines, the poles, the objects and the written files. gcc and clang give the same hashes. The look
* `craft_records` reads every built-in thing and craft back from its text (the
  same record, the same picture, the same catalogue), checks that the built-in
  things use between them every kind of part, of arm and of dress and every
  material, checks `like`, and refuses thirty-one broken records each on its
  line with its reason: unknown words, values out of their ranges, a thing of
  6 m, a first part that floats, a part that hangs from nothing, the names of
  the generator, of the hand-made kinds and of the roles. `craft_whole` draws
  every built-in thing and the catalogue of every built-in craft at 16, 24 and
  32 pixels, by day when new and when old and at dusk: the hard limits hold,
  twice gives the same, frame 8 is frame 0, a fire moves (by day too, when
  only its flames do), and a thing is as many tiles high and wide at every
  size within a quarter of a tile. `craft_limits` checks that the hard limits
  catch what they must, each on a record made to break it (a part set aside of
  what should carry it, a thing whose parts float six metres aside, legs wider
  than their ground, a thing without parts), that what is near them is kept
  (the same part if it floats, a part that overhangs, the legs on two tiles),
  and that nothing else is refused: two lights, seven lights, a closed ring, a
  lone pair of round parts, a lopsided stack, a head on a needle, a stack of
  nine, a part on a cap, a post of two centimetres (drawn a pixel wide) all
  read and draw. `craft_generated` checks for the seeds 1 to 200 that every
  thing holds the hard limits, that hardly a thing is mended and close to none
  drawn again, that a seed always gives the same craft and catalogue, the same
  with every compiler (the text of twelve against a hash), that a catalogue
  printed and read back draws the same and that the generator's names take no
  other record, and that the space is covered: every kind of part, arm,
  material, dress and light with every role; stacks of one part and of nine,
  one light and seven, groups of one to seven; needles of three metres, things
  as broad as their ground, heads four times as wide as their post; mirrored
  things and lopsided ones; no build more than a tenth of a role, and no two
  neighbouring seeds with the same builds. `craft_maps` reads a map with
  `craft`, `define object`, `define craft`, things by their names and by their
  roles back from its text, draws it the same, bakes it to the map drawn whole
  at 32 and at 16 pixels with the things in the JSON and the map for Tiled,
  checks that the detail layer keeps off what the things draw, refuses eleven
  broken maps each on its line, and checks the scenes: without a craft and
  with `plain` each is the map it was; with a craft no crate, barrel, pile of
  goods, lamp or sign is left, nothing stands on a line or a road, no light or
  container before a door, the containers by the huts of the village are not
  all one thing of the catalogue, and the town and the village read back and
  draw the same.
* `golden_tiles` holds hashes of the inks of every biome (the sample's too,
  a mix's, five generated biomes' and six loose looks'), of the sample maps,
  the things, the lines, the poles, the objects, the things of records, the
  catalogues of the built-in crafts and of three generated ones, a town and
  a village baked in a craft, and the written files. gcc and clang give the same hashes. The look
  is still worked on, so a round of look work writes this table anew and says
  why.
* `cpp/tests/verify/check_tiles.py DIR` reads the PNG, JSON, `.tsx` and
  `.tmx` files that `tilegen` wrote and rebuilds every map from them in
  Python. It must come out equal to the picture that `tilegen` wrote. For a
  layer of a line it also works out every tile's mask from the table (and,
  for a pipe, the sides by which its ends run on into the machines of the
  JSON), and for
  a static set of a line it rebuilds the small maps from the sheet and checks
  the edge set of the `.tsx`. The objects of a map must lie on it, apart from
  each other and from the ground of the buildings, and the map for Tiled must
  list them as the JSON does.

Limits:

* The `.tsx` and `.tmx` files follow the
  [TMX reference](https://doc.mapeditor.org/en/stable/reference/tmx-map-format/)
  and the terrain set has the form of Tiled's own example files. They are
  checked by `check_tiles.py`, not by Tiled itself.
* In the map for Tiled the things are one picture. Where two things overlap,
  a pixel can differ by one step of rounding from the baked picture.
* With rich matching nearly every place of a map has a tile of its own (the
  sample coast: 288 tiles for 308 places, 122 with `codes 1`), so the sheet
  of a baked map grows with the map. For a large map, bake with `codes 1`,
  use a static set, or make the tiles at run time with the library.
* 16-pixel tiles can be made (`Staging::T`), but the materials are tuned for
  32 pixels, and buildings are drawn for 32-pixel tiles only.

### Background

Methods for connectable tiles that this work looked at, with the sources:

* **Layouts for tile sets.** Corner sets (16 tiles for two grounds), edge
  sets, the 47-tile blob set and dual grids are ways to cut one drawing of a
  border into tiles.
  [cr31's Wang and blob tile pages](https://www.boristhebrave.com/permanent/24/06/cr31/stagecast/wang/intro.html),
  [Boris the Brave: Classification of Tilesets](https://www.boristhebrave.com/2021/11/14/classification-of-tilesets/),
  [Excalibur.js: dual tilemap autotiling](https://excaliburjs.com/blog/Dual%20Tilemap%20Autotiling%20Technique),
  [jess::codes on dual grids](https://www.youtube.com/watch?v=jEWFSv3ivTg),
  [Tiled: terrains](https://doc.mapeditor.org/en/stable/manual/terrain/),
  [Godot: using TileSets](https://docs.godotengine.org/en/stable/tutorials/2d/using_tilesets.html),
  [Mora: Procedural Pixel Art Tilemaps](https://dev.to/jhmciberman/procedural-pixel-art-tilemaps-57e2).
* **Tools that make tiles by procedure.**
  [Donitz: Procedural Tileset Generator](https://donitz.itch.io/procedural-tileset-generator),
  [Tilemancer](https://led.itch.io/tilemancer),
  [originlessgamer: Procedural Tile Generator](https://originlessgamer.itch.io/procedural-tile-generator).
* **Research.** Wang tiles and corner tiles make textures that do not repeat
  from a small set of tiles; the codes at the corners here come from that
  line of work.
  [Cohen et al. 2003, Wang Tiles for Image and Texture Generation](https://graphics.uni-konstanz.de/publikationen/Cohen2003WangTilesImage/Cohen2003WangTilesImage.pdf),
  [Lagae and Dutré 2006, An Alternative for Wang Tiles: Colored Edges versus Colored Corners](https://doi.org/10.1145/1183287.1183296),
  [Derouet-Jourdan et al. 2017, wall patterns with Wang tiles](https://arxiv.org/abs/1706.03950),
  [WaveFunctionCollapse](https://github.com/mxgmn/WaveFunctionCollapse),
  [Lai and Tai 2008, Transition Texture Synthesis](https://link.springer.com/article/10.1007/s11390-008-9130-2),
  [GameTileNet 2025](https://arxiv.org/abs/2507.02941).
* **Generative models.** Diffusion models can be made to produce tiles that
  repeat or that match a given border, and there are hosted tools that draw
  whole tile sets.
  [Tiled Diffusion (CVPR 2025)](https://arxiv.org/abs/2412.15185),
  [Content-aware Tile Generation (SIGGRAPH Asia 2024)](https://arxiv.org/abs/2409.14184),
  [PixelLab: Create Tileset](https://www.pixellab.ai/docs/tools/create-tileset),
  [Retro Diffusion tileset generator](https://retrodiffusion.ai/ai-tileset-generator),
  [Solstice tileset LoRA](https://huggingface.co/ThalisAI/solstice-tileset-lora).
* **Craft.** The drawing rules follow what pixel artists write about their
  own work.
  [Slynyrd Pixelblog 1: colour palettes](https://www.slynyrd.com/blog/2018/1/10/pixelblog-1-color-palettes),
  [Pixelblog 20: top-down tiles](https://www.slynyrd.com/blog/2019/8/27/pixelblog-20-top-down-tiles),
  [Pixelblog 28: side-view tiles](https://www.slynyrd.com/blog/2020/5/21/pixelblog-28-side-view-tiles),
  [Pixelblog 43: top-down tiles, part 2](https://www.slynyrd.com/blog/2023/3/26/pixelblog-43-top-down-tiles-part-2),
  [cure's pixel art tutorial](https://pixeljoint.com/forum/forum_posts.asp?TID=11299),
  [NESdev: Drawing terrain](https://www.nesdev.org/wiki/Drawing_terrain).
