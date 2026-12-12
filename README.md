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
to scatter over them, from flowers to trees, in nine palettes. Buildings
stand on the ground at the scale of the tiles (houses, town walls, the halls
of works, the modules of a station), each designed whole from the rectangle
a map gives it. Tiles are 32 x 32 pixels in full colour, with anti-aliased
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
# a town: its houses are cut into tiles of a layer of their own
./build/tilegen bake --scene town --out out
# the same town on tiles of 16 pixels
./build/tilegen bake --scene town --tile 16 --out out
# a map of your own, in another biome
./build/tilegen bake --map docs/tiles/pond.txt --biome autumn --out out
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
`built`, `machine`, `buildings`, `hero`, `lab`) write sheets to judge the
look by.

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
  size is right at all.
* The side view too: the turf and its overhang, the courses of brick, the
  planks of platforms, the back of a cave, and the things that grow or hang
  there.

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

**Things.** The detail layer has 301 pictures with alpha, placed by the
terrain: boulders, stones, tall and dry grass, flowers, lily pads, reeds,
puddles, leaves, mushrooms, bushes and three kinds of trees top-down; tufts,
flowers, toadstools, stones, vines, creepers, roots, hanging moss, dripstone,
bushes and the same trees in side view. Rocks and pines that stand in the
snow have snow on them.

**Trees.** A crown is not shaded as a ball: it is a bunch of leaf clusters,
each in one flat tone, lit from the upper left, with shade between the
boughs. There are broadleaved trees, pines and bare trees, each in several
sizes, and every biome has its own mix of them (the pine coast has mostly
pines, frost and the ashlands have dead trees). On grass, trees stand in
groves. On the ground `forest` they stand thick: paint that ground where a
wood should be. A tree is drawn over what lies behind it, so nothing small
is put where a crown would hide it. In side view a tree grows only under the
open sky, and stalactites and stalagmites grow on the rock of caves.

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
stand halls and modules on them (see Buildings, below).

![Works: halls of brick and iron with stacks, a yard of concrete, a canal with a quay](docs/tiles/works.png)

![A station in motion: modules whose lights run, decks whose lights run as Wireworld](docs/tiles/station.png)

**Biomes.** A biome is a palette and a set of habits (how much there is of
each kind of thing): temperate, pine coast, autumn, frost, savanna, swamp,
ashlands, twilight, lagoon. The shapes stay the same.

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
* cool or warm: every hue turned toward blue (more pines) or toward gold;
* soft or bold: close tones, light shadows and faint rims, or tones far
  apart, deep shadows and strong rims, bevels and contours;
* muted or vivid: earthy colours, or strong ones.

Each style leans much one way on one axis, clearly on a second, less on a
third and a little on the other two, so that every style is a look of its
own. A biome stays itself in every style (frost stays pale, autumn gold, the
ashlands dark, snow white, lava aglow), shadows stay in two steps and tones
in bands, most of a map stays calm, and the tiles of a set all have its
style, so they fit together as before.

A map that says `style 12` is drawn in the style of seed 12 whatever its own
seed, so it keeps its look while a new seed lays it out anew; `style classic`
is the look from before there were styles (the style of seed 0). Without the
line a map has the style of its seed. `tilegen bake` and `tilegen set` take
`--style 12` or `--style classic`, and the JSON of a baked map says its style.
In C++ it is `Tint::style` (-1 the seed's, 0 classic, k the style of seed k),
and `style_of(tint)` says what a style does (`tiles/style.hpp`). The pictures
above are in the classic style; `style_choice` and `style_maps` check that
the classic style is the old look to the bit, that each of the styles of
forty seeds is far from it on a contact sheet and stays within bounds, and
that their tiles fit at every size.

![One map in the classic style and in the styles of eight seeds](docs/tiles/styles.png)

### Buildings

Ground is made of tiles that fit together at their corners. A building is
made the other way round: a map says where it stands, as a rectangle of
tiles, and the building is designed for that rectangle as a whole, then
drawn over the ground and cut into tiles when the map is baked.

The scale is that of the tiles, and close to the proportions of the towns of
16-bit role-playing games: a tile of 32 pixels is about a metre, a person
would be a tile wide and one and a half high, a storey is two tiles of
front, a door is a tile wide and one and a half high, and a roof shows two
to four tiles. The rectangle holds all that is seen of a building from above
and in front, its roof and below that its front, and hides the ground under
it. Its shadow, the step before its door and the smoke of its chimney reach
a little beyond it.

Every building is seen as the ground is: from above, with what stands up
seen from the front, and a pixel of height lifts a point a pixel up the
screen. A wall that faces the front shows its face straight on, and the
roof above it its slopes as seen from above. A ridge that runs along the
front is a line across the screen; a gable that faces the front stands
straight on, with the ridge and the eaves running from it straight up the
screen and the far gable showing as an upturned V at the top. The roofs of
towers are pyramids seen from above, and the top of a stack is a ring round
its mouth.

![A town at the scale of its houses](docs/tiles/town.png)

A map lists its buildings after its keys:

```
building house 1 0 5 6
building house 7 1 5 5 wall stone roof slate shape facing storeys 2
```

that is the kind, the top left tile, the width and the height in tiles, then
any of the kind's choices and `seed`. What a map leaves out, the seed
chooses. Buildings may not stand on the same tiles.

| kind | tiles | choices |
| --- | --- | --- |
| `house` | 3 to 12 wide, 4 to 10 high | `wall` (`timber`, `stone`, `brick`, `boards`), `roof` (`shakes`, `slate`, `pantiles`, `thatch`), `shape` (`gable`: the ridge along the front; `hip`; `facing`: the gable facing the front, which needs room behind it, see below), `storeys` (`1`, `2`; two need five tiles of height), `paint` (of shutters and doors: `green`, `blue`, `red`, `ochre`), `smoke` (`no`, `yes`) |
| `rampart` | 12 to 64 wide, 14 to 64 high | a town wall round a court, with a tower at each corner and a gatehouse in the south wall: `wall` (`stone`, `brick`), `roof` (of the towers: `battlements`, `slate`), `storeys` (`1`: three tiles high, `2`: four), `paint` (of the banners) |
| `hall` | 5 to 16 wide, 5 to 12 high | a hall of the machine age with tall arched windows and a stack of brick: `wall` (`brick`, `iron`), `roof` (`tin`, `copper`, `slate`), `shape` (`gable`, `lantern`: a row of louvres along the ridge), `storeys`, `paint` (of the door), `smoke` (from the stack) |
| `module` | 3 to 12 wide, 3 to 10 high | a module of a station: `wall` (`plating`, `housing`), `shape` (of its roof: `vents`, `solar`), `storeys`, `paint` (its lights: `cyan`, `amber`, `green`, `red`) |

A gable that faces the front needs depth behind it for its roof to run
back: a house of one storey needs 5 tiles of height when it is 3 tiles
wide, 6 when 4 or 5 wide, 7 when 6 to 8 wide, and more when wider; one of
two storeys a tile or two more. A house without that room has its ridge
along the front where the map leaves the shape to the seed, and one storey
where the map asks for the gable to face the front but leaves the storeys
to the seed; a house that asks for what does not fit is refused, and the
message names the height it needs.

A rampart stands on the ring of its walls: the court inside is the map's,
and houses may stand in it. Its north wall shows its walk and the face it
turns to the court, its side walls their walks, its south wall its walk and
its outer face with the gate; the far side is drawn before every other
building, the near side in its turn.

![A walled town: a rampart with towers and a gatehouse, a moat, houses in the court](docs/tiles/walled.png)

A house's door is in the middle of its front (and so are the doors of halls
and modules), and it has a place for a window on every tile of its front.
Which places have one is a row of a
one-dimensional automaton that treats its left and its right neighbour alike
(rule 90 or 150), run for a few steps from a start that is its own mirror
image: every front is symmetric about its door, and no two in a street are
alike. The braces of a timber frame are set by the same rule. Buildings age
with the map (`weather`): moss gathers where the damp stays (low on the
slopes, on the slopes in shade), shingles fall, plaster comes away from the
wattle. In frost their roofs are under snow, with icicles at the eaves; at
dusk (the biome `twilight`) their windows are lit. Smoke rises from the
chimneys of some and the stacks of halls, in the loop of eight frames; the
lights of modules run along a band under their roofs, and their beacons
blink.

![The town at dusk](docs/tiles/town_dusk.png)

A baked map with buildings has a layer `buildings` after its ground: the
buildings cut into tiles, every different tile once, with eight frames where
smoke moves. The JSON lists every building with its choices and where its
door and windows are (`openings`, in pixels of the map), so that a game can
put the way in at the door. The things of the detail layer keep clear of
buildings. In C++, `draw_buildings` draws the buildings of a map over a
transparent picture, `building_openings` says where a door is, and
`render_map` draws a whole map (ground, buildings and things) without baking
it. `tilegen buildings` writes the town in every palette and at three ages,
its smoke in motion, every wall and roofing of a house in each shape, the
walled town, and the halls, modules and ramparts in their choices.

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
`details` (how much of the detail layer: 0 for none, 1 as tuned) and `codes`.
On the command line `--biome`, `--seed`, `--weather`, `--codes` and
`--details` go before what the file says. A top-down map can also list
buildings (see Buildings, above). `tilegen bake --scene NAME` bakes a sample
map (`coast`, `raised`, `village`, `badlands`, `woods`, `maze`, `town`,
`walled`, `winter`, `works`, `station`, `side`, `cave`) and writes it as text
too, as a starting point.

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
| `pond.tmx`, `pond_things_layer.png` | the map for Tiled: the layers of tiles, and all the things as one picture layer |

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
thing has its name (`kind`: `tree`, `bush`, `boulder`, `tuft` and so on), so
a game can let trees and boulders block the way at their feet. Each tile
also lists the `grounds` and `codes` at its corners (NW, NE, SW, SE), for a
game that wants to know what is walked on. Every layer says its `kind`:
`ground`, or `buildings` for the buildings cut into tiles, whose tiles list
their `cells` alone; the `buildings` of the map follow the layers.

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
format (`read_map`, `write_map`) and the writers of the JSON and Tiled files.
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
| diffusion-limited aggregation | particles that drift down and stick | the limbs of bare trees |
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
  that a building draws inside its rectangle and reach, that its front is
  solid and a mirror image about its door, that a rampart leaves its court
  clear, that smoke rises two pixels a frame and comes round in eight
  frames, that a baked map with buildings is its ground with the buildings
  drawn over it, in every frame, that no thing stands on a building, and
  that a map with buildings reads back from text.
* `golden_tiles` holds hashes of the inks of every biome, of the sample maps,
  the things and the written files. gcc and clang give the same hashes. The
  look is still worked on, so a round of look work writes this table anew
  and says why.
* `cpp/tests/verify/check_tiles.py DIR` reads the PNG, JSON, `.tsx` and
  `.tmx` files that `tilegen` wrote and rebuilds every map from them in
  Python. It must come out equal to the picture that `tilegen` wrote.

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
