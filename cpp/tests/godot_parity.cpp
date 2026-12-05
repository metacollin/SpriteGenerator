// Compares the C++ port against dumps produced by the original GDScript code
// running in Godot 3.5 (see tests/godot/reference.gd).
//
//   godot_parity sprites <reference_sprites.txt>
//   godot_parity noise   <reference_noise.txt>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "spritegen/generator.hpp"
#include "spritegen/noise.hpp"

using namespace spritegen;

static std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    std::istringstream in(s);
    while (std::getline(in, cur, sep)) out.push_back(cur);
    return out;
}

static uint32_t fnv32(const std::vector<uint8_t>& bytes) {
    uint32_t h = 2166136261u;
    for (uint8_t b : bytes) h = (h ^ b) * 16777619u;
    return h;
}

static int check_sprites(const char* path) {
    std::ifstream in(path);
    if (!in) {
        std::fprintf(stderr, "cannot open %s\n", path);
        return 2;
    }
    SpriteGenerator gen;
    Image img;
    std::string line;
    int total = 0, bad = 0;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        const auto f = split(line, '\t');
        if (f.size() < 7) continue;
        Params p;
        const uint64_t seed = std::stoull(f[0]);
        p.width = std::stoi(f[1]);
        p.height = std::stoi(f[2]);
        p.outline = f[3] == "1";
        gen.generate(seed, p);
        gen.render(img);

        std::string layers;
        for (const auto& l : gen.layers()) {
            if (!layers.empty()) layers += ',';
            layers += std::to_string(l.lifetime) + ":" + (l.eye ? "1" : "0");
        }
        char hash[16];
        std::snprintf(hash, sizeof hash, "%08x", fnv32(img.rgba));

        ++total;
        std::vector<std::string> problems;
        if (gen.name() != f[4]) problems.push_back("name '" + gen.name() + "' != '" + f[4] + "'");
        if (layers != f[5]) problems.push_back("layers " + layers + " != " + f[5]);
        if (hash != f[6]) {
            std::string msg = std::string("pixels ") + hash + " != " + f[6];
            if (f.size() > 7 && f[7].size() == img.rgba.size() * 2) {
                int diff = 0;
                for (std::size_t i = 0; i < img.rgba.size(); i += 4) {
                    const unsigned ref = std::stoul(f[7].substr(i * 2, 8), nullptr, 16);
                    const unsigned got = (img.rgba[i] << 24) | (img.rgba[i + 1] << 16) | (img.rgba[i + 2] << 8) | img.rgba[i + 3];
                    diff += ref != got;
                }
                msg += " (" + std::to_string(diff) + " pixels differ)";
            }
            problems.push_back(msg);
        }
        if (!problems.empty()) {
            ++bad;
            std::fprintf(stderr, "seed %s %sx%s outline=%s:\n", f[0].c_str(), f[1].c_str(), f[2].c_str(), f[3].c_str());
            for (const auto& m : problems) std::fprintf(stderr, "   %s\n", m.c_str());
        }
    }
    std::printf("sprites: %d/%d match the Godot reference\n", total - bad, total);
    return bad == 0 && total > 0 ? 0 : 1;
}

static int check_noise(const char* path) {
    std::ifstream in(path);
    if (!in) {
        std::fprintf(stderr, "cannot open %s\n", path);
        return 2;
    }
    const float cfg[][4] = {{5, 30.0f, 0.4f, 3.0f}, {3, 40.0f, 0.4f, 3.0f}, {3, 64.0f, 0.5f, 2.0f}};
    std::string line;
    long total = 0, bad_float = 0, bad_double = 0;
    int row = 0;
    while (std::getline(in, line)) {
        const auto f = split(line, '\t');
        if (f.size() < 3) continue;
        const int c = row++ % 3;
        OpenSimplexNoise nf, nd;
        for (OpenSimplexNoise* n : {&nf, &nd}) {
            n->octaves = static_cast<int>(cfg[c][0]);
            n->period = cfg[c][1];
            n->persistence = cfg[c][2];
            n->lacunarity = cfg[c][3];
            n->set_seed(static_cast<int32_t>(std::stoll(f[0])));
        }
        nd.octave_in_double = true;
        std::vector<float> expect;
        for (std::size_t i = 0; i + 8 <= f[2].size(); i += 8) {
            uint32_t bits = 0;
            for (int k = 3; k >= 0; --k) bits = (bits << 8) | std::stoul(f[2].substr(i + k * 2, 2), nullptr, 16);
            float v;
            std::memcpy(&v, &bits, 4);
            expect.push_back(v);
        }
        std::size_t k = 0;
        auto cmp = [&](float x, float y) {
            if (k >= expect.size()) return;
            const float a = nf.get_noise_2d(x, y), b = nd.get_noise_2d(x, y);
            bad_float += std::memcmp(&a, &expect[k], 4) != 0;
            bad_double += std::memcmp(&b, &expect[k], 4) != 0;
            ++k;
            ++total;
        };
        for (int y = -3; y < 140; ++y)
            for (int x = -3; x < 70; ++x) cmp(static_cast<float>(x), static_cast<float>(y));
        for (int i = 0; i < 2000; ++i) cmp(static_cast<float>(i * 0.173 - 50.0), static_cast<float>(i * 0.291 - 70.0));
    }
    std::printf("noise: %ld values; mismatches with float octaves: %ld, with double octaves: %ld\n", total,
                bad_float, bad_double);
    return bad_float == 0 && total > 0 ? 0 : 1;
}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: godot_parity sprites|noise <file>\n");
        return 2;
    }
    if (std::strcmp(argv[1], "noise") == 0) return check_noise(argv[2]);
    return check_sprites(argv[2]);
}
