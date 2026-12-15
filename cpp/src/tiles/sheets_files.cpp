// Tile sheets and baked maps as files (see sheets.hpp): JSON for games, and
// tilesets and maps for Tiled (the TMX format, as its reference describes it:
// doc.mapeditor.org/en/stable/reference/tmx-map-format).
//
// Every writer puts one thing on a line, so that what is written is easy to
// read and to compare.
#include <charconv>
#include <cstdio>
#include <string>
#include <system_error>

#include "spritegen/sheet.hpp"
#include "spritegen/tiles/sheets.hpp"
#include "spritegen/tiles/style.hpp"

namespace spritegen::tiles {

namespace {

std::string quoted(const std::string& s) { return "\"" + json_escape(s) + "\""; }

// What runs on into a thing of a record where a line ends beside it: "pipe", "conduit", "both", or "" (see craft.hpp).
std::string thing_takes(const Building& o) {
    const bool pipe = object_takes(o, "pipe"), conduit = object_takes(o, "conduit");
    return pipe && conduit ? "both" : pipe ? "pipe" : conduit ? "conduit" : "";
}

// The line of a JSON that says a style: the number of the seed whose style it
// is, or, for a registered style, how it was made ("mix lush:0.6 tidy:0.4");
// nothing for the classic style.
std::string style_line(uint64_t seed, int64_t style) {
    if (style < -1) {
        const Tint tint{0, seed, style};
        const Style& s = style_of(tint);
        return s.classic() ? std::string() : "  \"style\": " + quoted(style_name(s)) + ",\n";
    }
    const uint64_t n = style_number(Tint{0, seed, style});
    return n != 0 ? "  \"style\": " + std::to_string(n) + ",\n" : std::string();
}

std::string num(long long v) { return std::to_string(v); }

// The shortest text that reads back as the same double (a freedom: 0.5).
std::string shortest_number(double v) {
    char buf[64];
    const auto [end, ec] = std::to_chars(buf, buf + sizeof buf, v == 0 ? 0.0 : v);
    return ec == std::errc() ? std::string(buf, end) : std::string("0");
}

// "[1, 2, 3]"
template <class List>
std::string numbers(const List& list) {
    std::string s = "[";
    bool first = true;
    for (const auto v : list) {
        s += (first ? "" : ", ") + num(static_cast<long long>(v));
        first = false;
    }
    return s + "]";
}

std::string names(const std::vector<std::string>& list) {
    std::string s = "[";
    for (std::size_t k = 0; k < list.size(); ++k) s += (k ? ", " : "") + quoted(list[k]);
    return s + "]";
}

// Text for an attribute of XML.
std::string xml(const std::string& text) {
    std::string out;
    for (const char ch : text) {
        switch (ch) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default: out += ch;
        }
    }
    return out;
}

std::string attr(const char* name, const std::string& value) { return std::string(" ") + name + "=\"" + xml(value) + "\""; }
std::string attr(const char* name, long long value) { return std::string(" ") + name + "=\"" + num(value) + "\""; }

// A file's name without its folders and its ending: what Tiled calls a tileset.
std::string stem(const std::string& file) {
    const std::size_t slash = file.find_last_of("/\\");
    const std::string name = slash == std::string::npos ? file : file.substr(slash + 1);
    const std::size_t dot = name.find_last_of('.');
    return dot == std::string::npos || dot == 0 ? name : name.substr(0, dot);
}

const char* const kXmlHead = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
// The version of the format that has all that is written here (terrain sets of the corner kind).
const char* const kTmxVersion = "1.5";

// The frames of a tile that moves, as Tiled wants them.
std::string animation(int id, const std::vector<int>& cells) {
    std::string s = " <tile" + attr("id", id) + ">\n  <animation>\n";
    for (const int cell : cells) s += "   <frame" + attr("tileid", cell) + attr("duration", kFrameMs) + "/>\n";
    return s + "  </animation>\n </tile>\n";
}

// The colour that stands for a cell of a sheet: the mean of its pixels,
// weighted by how solid they are. Open air has none: a pale blue.
std::string colour_of(const Image& sheet, int x0, int y0, int T) {
    unsigned long long sum[3] = {0, 0, 0}, weight = 0;
    for (int y = y0; y < y0 + T; ++y)
        for (int x = x0; x < x0 + T; ++x) {
            const uint8_t* p = sheet.pixel(x, y);
            for (int k = 0; k < 3; ++k) sum[k] += static_cast<unsigned long long>(p[k]) * p[3];
            weight += p[3];
        }
    char buf[16];
    if (weight == 0) return "#a8c8e8";
    std::snprintf(buf, sizeof buf, "#%02x%02x%02x", static_cast<unsigned>((sum[0] + weight / 2) / weight), static_cast<unsigned>((sum[1] + weight / 2) / weight),
                  static_cast<unsigned>((sum[2] + weight / 2) / weight));
    return buf;
}

std::string layer_image(const std::string& base, const BakedLayer& layer) { return base + "_" + layer.name + ".png"; }

}  // namespace

// =========================================================== static sets ==

std::string set_json(const StaticSet& set, const SetInfo& info) {
    std::vector<std::string> grounds;
    std::vector<int> loops;  // of each ground by itself
    for (std::size_t k = 0; k < set.stack().size(); ++k) {
        grounds.push_back(name_of(set.stack()[k]));
        TileId pure;
        for (uint8_t& t : pure.ground) t = static_cast<uint8_t>(k);
        loops.push_back(frames_of(set.stack(), pure));
    }
    std::string s = "{\n";
    s += "  \"tilegen\": 1,\n";
    s += "  \"kind\": \"set\",\n";
    s += "  \"image\": " + quoted(info.image) + ",\n";
    s += "  \"tile\": " + num(set.tile_size()) + ",\n";
    s += "  \"columns\": " + num(set.columns()) + ",\n";
    s += "  \"rows\": " + num(set.rows()) + ",\n";
    s += "  \"span\": " + num(set.span()) + ",\n";
    s += "  \"units\": " + num(set.units()) + ",\n";
    s += "  \"codes\": " + num(set.codes()) + ",\n";
    s += "  \"variants\": " + num(set.variants()) + ",\n";
    s += "  \"frames\": " + num(set.frames()) + ",\n";
    s += "  \"frame_ms\": " + num(kFrameMs) + ",\n";
    s += "  \"stack\": " + quoted(info.stack) + ",\n";
    s += "  \"biome\": " + quoted(info.biome) + ",\n";
    s += "  \"seed\": " + std::to_string(info.seed) + ",\n";
    // (a set in the classic style says nothing of it, as sets did before there were styles)
    s += style_line(info.seed, info.style);
    s += "  \"weather\": " + num(info.weather) + ",\n";
    s += "  \"grounds\": " + names(grounds) + ",\n";
    s += "  \"ground_frames\": " + numbers(loops) + ",\n";
    s += "  \"blocks\": [\n";
    for (std::size_t k = 0; k < set.blocks().size(); ++k) {
        const SetBlock& b = set.blocks()[k];
        s += "    {\"low\": " + num(b.low) + ", \"high\": " + num(b.high) + ", \"variant\": " + num(b.variant) + ", \"unit\": " + num(b.unit) +
             ", \"frames\": " + num(b.frames) + "}" + (k + 1 < set.blocks().size() ? ",\n" : "\n");
    }
    s += "  ],\n";
    s += "  \"lookup\": [\n";
    s += "    \"A tile is named by the grounds and codes at its corners NW, NE, SW, SE, and a variant.\",\n";
    s += "    \"block = the block of its two grounds and of variant % variants (a tile of one ground: any block with that ground)\",\n";
    s += "    \"number = NE + 2 SE + 4 SW + 8 NW, counting 1 where the corner is the block's high ground\",\n";
    s += "    \"combination = ((code NW * codes + code NE) * codes + code SW) * codes + code SE\",\n";
    s += "    \"unit = block.unit + (frame % block.frames) * codes^4 + combination\",\n";
    s += "    \"(a tile moves if one of its grounds does: ground_frames says how many frames each ground has)\",\n";
    s += "    \"column = 16 * (unit % span) + number, row = floor(unit / span): the tile's pixels start at (column * tile, row * tile)\"\n";
    s += "  ]\n";
    s += "}\n";
    return s;
}

std::string set_tsx(const StaticSet& set, const Image& sheet, const SetInfo& info) {
    if (set.codes() != 1) return {};  // tiles of a rich set fit only where their codes agree, which a terrain set cannot say
    const int T = set.tile_size(), columns = set.columns(), span = set.span(), cells = set.rows() * columns;
    const std::vector<Ground>& stack = set.stack();
    std::string s = kXmlHead;
    s += "<tileset" + attr("version", kTmxVersion) + attr("name", stem(info.image)) + attr("tilewidth", T) + attr("tileheight", T) + attr("tilecount", cells) +
         attr("columns", columns) + ">\n";
    s += " <image" + attr("source", info.image) + attr("width", sheet.width) + attr("height", sheet.height) + "/>\n";
    // The tiles that move: the frames of a cell are the same cell of the units after its own.
    for (int cell = 0; cell < cells; ++cell) {
        const SetCell c = set.at(cell);
        if (c.block < 0 || c.frame != 0) continue;
        const int loop = frames_of(stack, c.id);
        if (loop < 2) continue;
        const int unit = (cell / columns) * span + (cell % columns) / 16, number = cell % 16;
        std::vector<int> frames;
        for (int f = 0; f < loop; ++f) frames.push_back(((unit + f) / span) * columns + 16 * ((unit + f) % span) + number);
        s += animation(cell, frames);
    }
    // The terrain set: a colour per ground, and for every tile the colours at its corners.
    s += " <wangsets>\n";
    s += "  <wangset" + attr("name", "grounds") + attr("type", "corner") + attr("tile", -1) + ">\n";
    for (std::size_t k = 0; k < stack.size(); ++k) {
        TileId pure;
        for (uint8_t& t : pure.ground) t = static_cast<uint8_t>(k);
        const int cell = set.cell(pure);
        const std::string colour = cell < 0 ? std::string("#808080") : colour_of(sheet, (cell % columns) * T, (cell / columns) * T, T);
        s += "   <wangcolor" + attr("name", name_of(stack[k])) + attr("color", colour) + attr("tile", cell) + attr("probability", 1) + "/>\n";
    }
    for (int cell = 0; cell < cells; ++cell) {
        const SetCell c = set.at(cell);
        if (c.block < 0 || c.frame != 0) continue;
        // top, top right, right, bottom right, bottom, bottom left, left, top left; 0 where there is none; colours count from 1
        const std::string id = "0," + num(c.id.ground[1] + 1) + ",0," + num(c.id.ground[3] + 1) + ",0," + num(c.id.ground[2] + 1) + ",0," + num(c.id.ground[0] + 1);
        s += "   <wangtile" + attr("tileid", cell) + attr("wangid", id) + "/>\n";
    }
    s += "  </wangset>\n";
    s += " </wangsets>\n";
    s += "</tileset>\n";
    return s;
}

// ============================================================= line sets ==

std::string line_set_json(const LineSet& set, const SetInfo& info) {
    const LineDrawer& d = set.drawer();
    const LineKind& kind = d.kind();
    std::vector<std::string> fittings;
    for (const char* f : kind.fittings) fittings.push_back(f);
    std::string s = "{\n";
    s += "  \"tilegen\": 1,\n";
    s += "  \"kind\": \"lines\",\n";
    s += "  \"line\": " + quoted(kind.name) + ",\n";
    s += "  \"design\": " + quoted(kind.designs[static_cast<std::size_t>(d.look().design)]) + ",\n";
    s += "  \"image\": " + quoted(info.image) + ",\n";
    s += "  \"tile\": " + num(set.tile_size()) + ",\n";
    s += "  \"columns\": " + num(set.columns()) + ",\n";
    s += "  \"rows\": " + num(set.rows()) + ",\n";
    s += "  \"cells_per_frame\": " + num(set.cells_per_frame()) + ",\n";
    s += "  \"frames\": " + num(set.frames()) + ",\n";
    s += "  \"frame_ms\": " + num(kFrameMs) + ",\n";
    s += "  \"biome\": " + quoted(info.biome) + ",\n";
    s += "  \"seed\": " + std::to_string(info.seed) + ",\n";
    s += style_line(info.seed, info.style);
    s += "  \"weather\": " + num(info.weather) + ",\n";
    s += "  \"sides\": \"N 1, E 2, S 4, W 8\",\n";
    s += "  \"fittings\": " + names(fittings) + ",\n";
    s += "  \"patterns\": " + num(d.patterns()) + ",\n";
    // every tile of frame 0 (the empty cell of mask 0 too), with its cells in every frame
    s += "  \"tiles\": [\n";
    std::vector<std::string> rows;
    for (int cell = 0; cell < set.cells_per_frame(); ++cell) {
        const LineSet::Cell c = set.at(cell);
        if (c.mask < 0) continue;
        std::vector<int> cells;
        const LineTile t{static_cast<uint8_t>(c.mask), static_cast<uint8_t>(c.variant), static_cast<uint8_t>(c.pattern)};
        for (int f = 0; f < set.frames(); ++f) cells.push_back(set.cell(t, f));
        rows.push_back("    {\"mask\": " + num(c.mask) + ", \"variant\": " + num(c.variant) + ", \"pattern\": " + num(c.pattern) + ", \"cells\": " + numbers(cells) + "}");
    }
    for (std::size_t k = 0; k < rows.size(); ++k) s += rows[k] + (k + 1 < rows.size() ? ",\n" : "\n");
    s += "  ],\n";
    s += "  \"lookup\": [\n";
    s += "    \"A tile of a line is named by its mask, the sides it leaves by (N 1, E 2, S 4, W 8: its neighbours on the line), a variant and a pattern.\",\n";
    s += "    \"A variant k > 0 is a fitting (fittings[k - 1]) of a straight tile, mask 5 or 10; on other tiles variants count as 0.\",\n";
    s += "    \"A pattern p > 0 lays the middle of a straight tile without a fitting anew (patterns says how many there are, 0 included); elsewhere patterns count as 0.\",\n";
    s += "    \"index = mask for variant 0 and pattern 0; index = 16 + 2 * (variant - 1) + (1 if mask is 10) for a fitting\",\n";
    s += "    \"index = 16 + 2 * length(fittings) + 2 * (pattern - 1) + (1 if mask is 10) for a pattern\",\n";
    s += "    \"cell = (frame % frames) * cells_per_frame + index: the tile's pixels start at ((cell % columns) * tile, floor(cell / columns) * tile)\",\n";
    s += "    \"(mask 0 is no line: its cell is empty)\"\n";
    s += "  ]\n";
    s += "}\n";
    return s;
}

std::string line_set_tsx(const LineSet& set, const Image& sheet, const SetInfo& info) {
    const LineDrawer& d = set.drawer();
    const int T = set.tile_size(), columns = set.columns(), cells = set.rows() * columns;
    std::string s = kXmlHead;
    s += "<tileset" + attr("version", kTmxVersion) + attr("name", stem(info.image)) + attr("tilewidth", T) + attr("tileheight", T) + attr("tilecount", cells) +
         attr("columns", columns) + ">\n";
    s += " <image" + attr("source", info.image) + attr("width", sheet.width) + attr("height", sheet.height) + "/>\n";
    // the tiles with a fitting are less likely than the plain ones, so that the brush leaves most of a line plain (the
    // patterns of the middle of a wall are as likely as its plain tiles); the tiles that move have their frames
    for (int cell = 0; cell < set.cells_per_frame(); ++cell) {
        const LineSet::Cell c = set.at(cell);
        if (c.mask <= 0) continue;
        const bool fitted = c.variant > 0, moves = set.frames() > 1;
        if (!fitted && !moves) continue;
        s += " <tile" + attr("id", cell) + (fitted ? " probability=\"0.15\"" : "") + (moves ? ">\n" : "/>\n");
        if (!moves) continue;
        s += "  <animation>\n";
        for (int f = 0; f < set.frames(); ++f)
            s += "   <frame" + attr("tileid", set.cell(LineTile{static_cast<uint8_t>(c.mask), static_cast<uint8_t>(c.variant), static_cast<uint8_t>(c.pattern)}, f)) +
                 attr("duration", kFrameMs) + "/>\n";
        s += "  </animation>\n </tile>\n";
    }
    // the edge set: one colour, the line; a tile has it on the edges that the line crosses
    const int straight = set.cell(LineTile{kLineE | kLineW, 0});
    s += " <wangsets>\n";
    s += "  <wangset" + attr("name", d.kind().name) + attr("type", "edge") + attr("tile", straight) + ">\n";
    s += "   <wangcolor" + attr("name", d.kind().name) + attr("color", colour_of(sheet, (straight % columns) * T, (straight / columns) * T, T)) + attr("tile", straight) +
         attr("probability", 1) + "/>\n";
    for (int cell = 0; cell < set.cells_per_frame(); ++cell) {
        const LineSet::Cell c = set.at(cell);
        if (c.mask <= 0) continue;
        // top, top right, right, bottom right, bottom, bottom left, left, top left: edges only
        const auto side = [&](int bit) { return std::string((c.mask & bit) ? "1" : "0"); };
        const std::string id = side(kLineN) + ",0," + side(kLineE) + ",0," + side(kLineS) + ",0," + side(kLineW) + ",0";
        s += "   <wangtile" + attr("tileid", cell) + attr("wangid", id) + "/>\n";
    }
    s += "  </wangset>\n";
    s += " </wangsets>\n";
    s += "</tileset>\n";
    return s;
}

// ============================================================ baked maps ==

std::string baked_json(const Baked& b, const std::string& base) {
    std::string s = "{\n";
    s += "  \"tilegen\": 1,\n";
    s += "  \"kind\": \"map\",\n";
    s += std::string("  \"view\": ") + (b.view == View::top ? "\"top\"" : "\"side\"") + ",\n";
    s += "  \"tile\": " + num(b.T) + ",\n";
    s += "  \"width\": " + num(b.W) + ",\n";
    s += "  \"height\": " + num(b.H) + ",\n";
    s += "  \"frames\": " + num(b.frames) + ",\n";
    s += "  \"frame_ms\": " + num(kFrameMs) + ",\n";
    s += "  \"biome\": " + quoted(b.biome) + ",\n";
    // (a map in the classic architecture says nothing of it, as maps did before architectures were records)
    if (b.architecture != "classic") s += "  \"architecture\": " + quoted(b.architecture) + ",\n";
    s += "  \"seed\": " + std::to_string(b.seed) + ",\n";
    // (a map in the classic style says nothing of it, as maps did before there were styles; a mix is said as the map says it)
    s += b.mix.empty() ? style_line(b.seed, b.style) : "  \"style\": " + quoted(write_mix(b.mix)) + ",\n";
    // (a map without freedom says nothing of it, as maps did before there was a loose mode)
    if (!b.freedom.none()) s += "  \"freedom\": {\"biome\": " + shortest_number(b.freedom.biome) + ", \"style\": " + shortest_number(b.freedom.style) + "},\n";
    s += "  \"weather\": " + num(b.weather) + ",\n";
    s += "  \"codes\": " + num(b.codes) + ",\n";
    s += "  \"corners\": \"NW, NE, SW, SE\",\n";
    s += "  \"empty\": -1,\n";  // in the table of a layer: nothing is drawn at this place
    s += "  \"layers\": [\n";
    for (std::size_t l = 0; l < b.layers.size(); ++l) {
        const BakedLayer& layer = b.layers[l];
        s += "    {\n";
        s += "      \"name\": " + quoted(layer.name) + ",\n";
        s += std::string("      \"kind\": ") + (layer.is_line ? "\"lines\"" : layer.poles ? "\"poles\"" : layer.whole ? "\"standing\"" : "\"ground\"") + ",\n";
        s += "      \"image\": " + quoted(layer_image(base, layer)) + ",\n";
        s += "      \"columns\": " + num(layer.columns) + ",\n";
        if (layer.is_line) {
            // a line: its kind and design, the fittings that its variants carry (variant k: fittings[k - 1]), and how many
            // patterns the middle of a straight tile has
            const LineKind* kind = find_line_kind(layer.kind);
            std::vector<std::string> fittings;
            if (kind)
                for (const char* f : kind->fittings) fittings.push_back(f);
            s += "      \"line\": " + quoted(layer.kind) + ",\n";
            s += "      \"design\": " + quoted(layer.design) + ",\n";
            s += "      \"sides\": \"N 1, E 2, S 4, W 8\",\n";
            s += "      \"fittings\": " + names(fittings) + ",\n";
            s += "      \"patterns\": " + num(kind ? kind->patterns : 1) + ",\n";
        } else {
            s += "      \"grounds\": " + names(layer.grounds) + ",\n";
        }
        s += "      \"tiles\": [\n";
        for (std::size_t k = 0; k < layer.tiles.size(); ++k) {
            const BakedTile& t = layer.tiles[k];
            if (layer.is_line)
                s += "        {\"mask\": " + num(layer.line[k].mask) + ", \"variant\": " + num(layer.line[k].variant) + ", \"pattern\": " + num(layer.line[k].pattern) +
                     ", \"cells\": " + numbers(t.cells) + "}" + (k + 1 < layer.tiles.size() ? ",\n" : "\n");
            else if (layer.whole)
                s += "        {\"cells\": " + numbers(t.cells) + "}" + (k + 1 < layer.tiles.size() ? ",\n" : "\n");
            else
                s += "        {\"grounds\": " + numbers(t.id.ground) + ", \"codes\": " + numbers(t.id.code) + ", \"variant\": " + num(t.id.variant) + ", \"cells\": " +
                     numbers(t.cells) + "}" + (k + 1 < layer.tiles.size() ? ",\n" : "\n");
        }
        s += "      ],\n";
        s += "      \"map\": [\n";
        for (int j = 0; j < b.H; ++j) {
            s += "        ";
            for (int i = 0; i < b.W; ++i) {
                const bool last = j + 1 == b.H && i + 1 == b.W;
                s += num(layer.index[static_cast<std::size_t>(j) * static_cast<std::size_t>(b.W) + static_cast<std::size_t>(i)]) + (last ? "" : i + 1 == b.W ? "," : ", ");
            }
            s += "\n";
        }
        s += "      ]\n";
        s += std::string("    }") + (l + 1 < b.layers.size() ? ",\n" : "\n");
    }
    s += "  ],\n";
    // The buildings, with every choice made, the tiles they stand on, and where their doors and windows are (in pixels of the map).
    s += "  \"buildings\": [\n";
    for (std::size_t k = 0; k < b.buildings.size(); ++k) {
        const Building& bd = b.buildings[k];
        s += "    {\"kind\": " + quoted(bd.kind) + ", \"x\": " + num(bd.x) + ", \"y\": " + num(bd.y) + ", \"w\": " + num(bd.w) + ", \"h\": " + num(bd.h);
        for (const BuildingChoice& c : building_choices(bd.kind)) {
            const int v = building_choice(bd, c.key);
            if (v >= 0 && v < static_cast<int>(c.values.size())) s += ", " + quoted(c.key) + ": " + quoted(c.values[static_cast<std::size_t>(v)]);
        }
        s += ", \"seed\": " + std::to_string(bd.seed);
        // (its architecture, if it is another than the map's)
        if (bd.architecture != b.architecture_number) s += ", \"architecture\": " + quoted(architecture_record(bd.architecture).name);
        {
            // the parts of a building besides its main volume
            s += ", \"parts\": [";
            const std::vector<std::string> parts = building_parts(bd, b.seed);
            for (std::size_t q = 0; q < parts.size(); ++q) s += std::string(q ? ", " : "") + quoted(parts[q]);
            s += "]";
        }
        s += ", \"ground\": [";
        const std::vector<Box> ground = building_ground(bd, b.seed, b.T);
        for (std::size_t g = 0; g < ground.size(); ++g)
            s += std::string(g ? ", " : "") + "[" + num(ground[g].x0) + ", " + num(ground[g].y0) + ", " + num(ground[g].x1) + ", " + num(ground[g].y1) + "]";
        s += "], \"openings\": [";
        const std::vector<BuildingOpening> open = building_openings(bd, b.seed, b.T);
        for (std::size_t o = 0; o < open.size(); ++o)
            s += std::string(o ? ", " : "") + "{\"door\": " + (open[o].door ? "true" : "false") + ", \"box\": [" + num(open[o].x0) + ", " + num(open[o].y0) + ", " +
                 num(open[o].x1) + ", " + num(open[o].y1) + "]}";
        s += "]}" + std::string(k + 1 < b.buildings.size() ? ",\n" : "\n");
    }
    s += "  ],\n";
    // The objects, with every choice made: the tiles they stand on are their rectangles.
    s += "  \"objects\": [\n";
    for (std::size_t k = 0; k < b.objects.size(); ++k) {
        const Building& o = b.objects[k];
        s += "    {\"kind\": " + quoted(o.kind) + ", \"x\": " + num(o.x) + ", \"y\": " + num(o.y) + ", \"w\": " + num(o.w) + ", \"h\": " + num(o.h);
        for (const BuildingChoice& c : object_choices(o.kind)) {
            const int v = object_choice(o, c.key);
            if (v >= 0 && v < static_cast<int>(c.values.size())) s += ", " + quoted(c.key) + ": " + quoted(c.values[static_cast<std::size_t>(v)]);
        }
        if (o.thing >= 0) {
            // (a thing of a record: see craft.hpp; and the lines that run on into it, if any)
            s += ", \"role\": " + quoted(thing_record(o.thing).role);
            if (!thing_takes(o).empty()) s += ", \"takes\": " + quoted(thing_takes(o));
        }
        s += ", \"seed\": " + std::to_string(o.seed) + "}" + (k + 1 < b.objects.size() ? ",\n" : "\n");
    }
    s += "  ],\n";
    if (!b.poles.empty()) {
        // the lines of poles: the tiles of the points of each path, and where its poles stand
        s += "  \"poles\": [\n";
        for (std::size_t k = 0; k < b.poles.size(); ++k) {
            std::string points, sites;
            for (const auto& [i, j] : b.poles[k].points) points += std::string(points.empty() ? "" : ", ") + "[" + num(i) + ", " + num(j) + "]";
            for (const auto& [i, j] : pole_sites(b.poles[k], b.T)) sites += std::string(sites.empty() ? "" : ", ") + "[" + num(i) + ", " + num(j) + "]";
            s += "    {\"points\": [" + points + "], \"poles\": [" + sites + "]}" + (k + 1 < b.poles.size() ? ",\n" : "\n");
        }
        s += "  ],\n";
    }
    if (b.things_after < 0) {
        s += "  \"things\": null\n";
    } else {
        s += "  \"things\": {\n";
        s += "    \"after_layer\": " + num(b.things_after) + ",\n";
        s += "    \"image\": " + quoted(base + "_things.png") + ",\n";
        s += "    \"kinds\": [\n";
        for (std::size_t k = 0; k < b.thing.size(); ++k) {
            const BakedThing& t = b.thing[k];
            s += "      {\"kind\": " + quoted(t.kind) + ", \"x\": " + num(t.x) + ", \"y\": " + num(t.y) + ", \"w\": " + num(t.w) + ", \"h\": " + num(t.h) +
                 ", \"foot_x\": " + num(t.foot_x) + ", \"foot_y\": " + num(t.foot_y) + ", \"flat\": " + (t.flat ? "true" : "false") + "}" +
                 (k + 1 < b.thing.size() ? ",\n" : "\n");
        }
        s += "    ],\n";
        s += "    \"placed\": [\n";
        for (std::size_t k = 0; k < b.placed.size(); ++k) {
            const BakedPlaced& p = b.placed[k];
            s += "      [" + num(p.thing) + ", " + num(p.x) + ", " + num(p.y) + "]" + (k + 1 < b.placed.size() ? ",\n" : "\n");
        }
        s += "    ]\n";
        s += "  }\n";
    }
    s += "}\n";
    return s;
}

std::string baked_tsx(const Baked& b, std::size_t layer, const std::string& base) {
    const BakedLayer& of = b.layers[layer];
    const std::string image = layer_image(base, of);
    std::string s = kXmlHead;
    s += "<tileset" + attr("version", kTmxVersion) + attr("name", stem(image)) + attr("tilewidth", b.T) + attr("tileheight", b.T) +
         attr("tilecount", (of.sheet.width / b.T) * (of.sheet.height / b.T)) + attr("columns", of.columns) + ">\n";
    s += " <image" + attr("source", image) + attr("width", of.sheet.width) + attr("height", of.sheet.height) + "/>\n";
    for (const BakedTile& tile : of.tiles)
        if (tile.cells.size() > 1) s += animation(tile.cells[0], tile.cells);
    s += "</tileset>\n";
    return s;
}

std::string baked_tmx(const Baked& b, const std::string& base) {
    const int things = b.things_after >= 0 ? 1 : 0, objects = b.objects.empty() ? 0 : 1;
    std::string s = kXmlHead;
    s += "<map" + attr("version", kTmxVersion) + attr("orientation", "orthogonal") + attr("renderorder", "right-down") + attr("width", b.W) + attr("height", b.H) +
         attr("tilewidth", b.T) + attr("tileheight", b.T) + attr("infinite", 0) + attr("nextlayerid", static_cast<long long>(b.layers.size()) + things + objects + 1) +
         attr("nextobjectid", static_cast<long long>(b.objects.size()) + 1) + ">\n";
    // A tile's number in the map is its cell plus the first number of its tileset; 0 is no tile.
    std::vector<int> first;
    int next = 1;
    for (const BakedLayer& layer : b.layers) {
        first.push_back(next);
        s += " <tileset" + attr("firstgid", next) + attr("source", stem(layer_image(base, layer)) + ".tsx") + "/>\n";
        next += (layer.sheet.width / b.T) * (layer.sheet.height / b.T);
    }
    int id = 1;
    for (std::size_t l = 0; l < b.layers.size(); ++l) {
        s += " <layer" + attr("id", id++) + attr("name", b.layers[l].name) + attr("width", b.W) + attr("height", b.H) + ">\n";
        s += "  <data" + attr("encoding", "csv") + ">\n";
        for (int j = 0; j < b.H; ++j) {
            for (int i = 0; i < b.W; ++i) {
                const int cell = b.cell(l, i, j);
                s += num(cell < 0 ? 0 : first[l] + cell) + (i + 1 < b.W || j + 1 < b.H ? "," : "");
            }
            s += "\n";
        }
        s += "</data>\n";
        s += " </layer>\n";
        if (static_cast<int>(l) != b.things_after) continue;
        s += " <imagelayer" + attr("id", id++) + attr("name", "things") + ">\n";
        s += "  <image" + attr("source", base + "_things_layer.png") + attr("width", b.W * b.T) + attr("height", b.H * b.T) + "/>\n";
        s += " </imagelayer>\n";
    }
    if (objects) {
        // the objects as Tiled objects: the rectangle of the ground each stands on (in pixels), its kind, its choices
        s += " <objectgroup" + attr("id", id++) + attr("name", "objects") + ">\n";
        for (std::size_t k = 0; k < b.objects.size(); ++k) {
            const Building& o = b.objects[k];
            s += "  <object" + attr("id", static_cast<long long>(k) + 1) + attr("name", o.kind) + attr("type", o.kind) + attr("x", o.x * b.T) + attr("y", o.y * b.T) +
                 attr("width", o.w * b.T) + attr("height", o.h * b.T) + ">\n";
            s += "   <properties>\n";
            for (const BuildingChoice& c : object_choices(o.kind)) {
                const int v = object_choice(o, c.key);
                if (v >= 0 && v < static_cast<int>(c.values.size())) s += "    <property" + attr("name", c.key) + attr("value", c.values[static_cast<std::size_t>(v)]) + "/>\n";
            }
            if (o.thing >= 0) s += "    <property" + attr("name", "role") + attr("value", thing_record(o.thing).role) + "/>\n";  // (a thing of a record)
            if (o.thing >= 0 && !thing_takes(o).empty()) s += "    <property" + attr("name", "takes") + attr("value", thing_takes(o)) + "/>\n";
            s += "    <property" + attr("name", "seed") + attr("value", std::to_string(o.seed)) + "/>\n";
            s += "   </properties>\n";
            s += "  </object>\n";
        }
        s += " </objectgroup>\n";
    }
    s += "</map>\n";
    return s;
}

}  // namespace spritegen::tiles
