// Tile generator: the leanings of a world.
//
// What the things of one world have in common. A world's seed draws one set of
// leanings, and the generators of plants, architectures and crafts (and of a
// biome's colours) are given it and lean their draws toward it: so the plants,
// the buildings and the things of one seed look as if they belong together, a
// theme, while those of another seed look otherwise.
//
// Every leaning is a number from 0 to 1; 0.5 leans nowhere. `pull` says how
// strongly a generator follows them: at 0 it draws as if it had no leanings (the
// same records, to the bit), at 1 they decide wherever they can. A leaning never
// rules a form out: it moves the weights of choices and pushes numbers within
// their ranges, so every form can still occur, only seldom against the leanings.
#pragma once

namespace spritegen::tiles {

struct Leanings {
    double round = 0.5;   // 0 angular: blocks, prisms, flat tops, square sections, spikes, facets; 1 round: drums, domes, caps, pods, curves, arches
    double tall = 0.5;    // 0 low and broad; 1 tall and slender
    double heavy = 0.5;   // 0 thin and light: threads, poles, open frames, stilts; 1 massive: thick bodies, solid volumes
    double ornate = 0.5;  // 0 plain, bare surfaces; 1 rich: marks, bands, studs, ornament, many small parts
    double order = 0.5;   // 0 wild: lean, asymmetry, tangles, scatter; 1 ordered: symmetry, rows, regular whorls, grids
    double glow = 0.5;    // 0 nothing glows; 1 much glows: pods, windows, lights, crystals lit from within
    double pull = 0.0;    // how strongly a generator follows them: 0 not at all, 1 wherever it can
};

}  // namespace spritegen::tiles
