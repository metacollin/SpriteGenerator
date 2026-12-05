// spritegen: command line front end for the sprite generator.
//
// Generates sprites for a range of seeds in parallel (one generator per
// thread) and writes them as PNG files, or packs them into one sprite sheet.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "spritegen/generator.hpp"
#include "spritegen/noise.hpp"
#include "spritegen/png.hpp"

namespace fs = std::filesystem;
using namespace spritegen;

namespace {

struct Options {
    Params params;
    uint64_t seed = 0;
    bool seed_given = false;
    std::vector<uint64_t> seeds;  // explicit list (--seeds)
    long long count = 1;
    int scale = 1;
    int frames = 1;
    float amplitude = 2.0f;
    std::string out_dir = "sprites";
    int sheet_cols = 0;  // > 0: write a single sheet
    unsigned threads = 0;
    bool bench = false;
    bool quiet = false;
    int png_level = 6;
};

void usage(FILE* f) {
    std::fprintf(f,
R"(usage: spritegen [options]

Procedural pixel-art sprite generator (C++ port of the Godot SpriteGenerator).
A seed produces the same sprite and name as the original Godot version.

Sprite:
  -W, --width N         sprite width in cells (default 45)
  -H, --height N        sprite height in cells (default 45)
  -c, --colors N        palette size (default 12)
      --no-outline      disable the black outline
Seeds:
  -s, --seed S          first seed; sprites use S, S+1, ... (default: random)
  -n, --count N         number of sprites (default 1)
      --seeds a,b,c     explicit list of seeds (overrides --seed/--count)
Output:
  -o, --out DIR         output directory (default "sprites")
  -x, --scale N         integer upscale factor (default 1)
  -f, --frames N        export N animation frames as a horizontal strip
  -a, --amplitude PX    animation bob amplitude in pixels (default 2)
      --sheet COLS      pack all sprites into DIR/sheet.png with COLS columns
      --png-level L     zlib level 0-9 (default 6)
Performance:
  -j, --threads N       worker threads (default: all hardware threads)
      --bench           generate and render only (no files); print throughput
  -q, --quiet           do not print names
  -h, --help

Files: DIR/<seed>.png (or DIR/sheet.png) plus DIR/manifest.tsv (seed, name, file).
)");
}

bool parse_u64(const char* s, uint64_t& out) {
    char* end = nullptr;
    errno = 0;
    const unsigned long long v = std::strtoull(s, &end, 0);
    if (errno || end == s || *end) return false;
    out = v;
    return true;
}

bool parse_int(const char* s, long long lo, long long hi, long long& out) {
    char* end = nullptr;
    errno = 0;
    const long long v = std::strtoll(s, &end, 0);
    if (errno || end == s || *end || v < lo || v > hi) return false;
    out = v;
    return true;
}

[[noreturn]] void die(const std::string& msg) {
    std::fprintf(stderr, "spritegen: %s\n", msg.c_str());
    std::exit(2);
}

Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto val = [&]() -> const char* {
            if (i + 1 >= argc) die("missing value for " + a);
            return argv[++i];
        };
        auto num = [&](long long lo, long long hi) {
            long long v;
            const char* s = val();
            if (!parse_int(s, lo, hi, v)) die("invalid value for " + a + ": " + s);
            return v;
        };
        if (a == "-h" || a == "--help") {
            usage(stdout);
            std::exit(0);
        } else if (a == "-W" || a == "--width") {
            o.params.width = static_cast<int>(num(1, 4096));
        } else if (a == "-H" || a == "--height") {
            o.params.height = static_cast<int>(num(1, 4096));
        } else if (a == "-c" || a == "--colors") {
            o.params.colors = static_cast<int>(num(2, 256));
        } else if (a == "--no-outline") {
            o.params.outline = false;
        } else if (a == "-s" || a == "--seed") {
            const char* s = val();
            if (!parse_u64(s, o.seed)) die(std::string("invalid seed: ") + s);
            o.seed_given = true;
        } else if (a == "-n" || a == "--count") {
            o.count = num(1, 1LL << 40);
        } else if (a == "--seeds") {
            std::string list = val();
            std::size_t pos = 0;
            while (pos <= list.size()) {
                const std::size_t comma = list.find(',', pos);
                const std::string item = list.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
                uint64_t v;
                if (!parse_u64(item.c_str(), v)) die("invalid seed in --seeds: " + item);
                o.seeds.push_back(v);
                if (comma == std::string::npos) break;
                pos = comma + 1;
            }
        } else if (a == "-o" || a == "--out") {
            o.out_dir = val();
        } else if (a == "-x" || a == "--scale") {
            o.scale = static_cast<int>(num(1, 64));
        } else if (a == "-f" || a == "--frames") {
            o.frames = static_cast<int>(num(1, 1024));
        } else if (a == "-a" || a == "--amplitude") {
            const char* s = val();
            char* end = nullptr;
            o.amplitude = std::strtof(s, &end);
            if (end == s || *end || o.amplitude < 0 || o.amplitude > 1000) die(std::string("invalid amplitude: ") + s);
        } else if (a == "--sheet") {
            o.sheet_cols = static_cast<int>(num(1, 1 << 16));
        } else if (a == "--png-level") {
            o.png_level = static_cast<int>(num(0, 9));
        } else if (a == "-j" || a == "--threads") {
            o.threads = static_cast<unsigned>(num(1, 4096));
        } else if (a == "--bench") {
            o.bench = true;
        } else if (a == "-q" || a == "--quiet") {
            o.quiet = true;
        } else {
            usage(stderr);
            die("unknown option " + a);
        }
    }
    if (o.seeds.empty()) {
        if (!o.seed_given) {
            std::random_device rd;
            o.seed = (static_cast<uint64_t>(rd()) << 32 | rd()) & 0xFFFFFFFFu;  // like randi()
        }
        o.seeds.resize(static_cast<std::size_t>(o.count));
        for (long long i = 0; i < o.count; ++i) o.seeds[i] = o.seed + static_cast<uint64_t>(i);
    }
    if (o.threads == 0) o.threads = std::max(1u, std::thread::hardware_concurrency());
    o.threads = static_cast<unsigned>(std::min<std::size_t>(o.threads, o.seeds.size()));
    return o;
}

inline uint64_t mix64(uint64_t z) {
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

// Fast 64-bit hash of an image (dimensions + pixels).
uint64_t image_hash(const Image& img) {
    uint64_t h = mix64((static_cast<uint64_t>(img.width) << 32) | static_cast<uint32_t>(img.height));
    const uint8_t* p = img.rgba.data();
    const std::size_t n = img.rgba.size();
    std::size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t w;
        std::memcpy(&w, p + i, 8);
        h = ((h ^ w) * 0x9E3779B97F4A7C15ULL);
        h ^= h >> 29;
    }
    for (; i < n; ++i) h = (h ^ p[i]) * 0x100000001B3ULL;
    return mix64(h ^ n);
}

// Renders the current sprite of `gen` according to the options.
void render(const SpriteGenerator& gen, const Options& o, Image& img) {
    if (o.frames > 1) {
        gen.render_strip(img, o.frames, o.amplitude);
    } else {
        gen.render(img);
    }
    if (o.scale > 1) img = upscale(img, o.scale);
}

}  // namespace

int main(int argc, char** argv) {
    const Options o = parse(argc, argv);
    const std::size_t n = o.seeds.size();

    if (!o.bench) {
        std::error_code ec;
        fs::create_directories(o.out_dir, ec);
        if (ec) die("cannot create " + o.out_dir + ": " + ec.message());
    }

    // Sheet geometry: every tile has the same size for a given configuration.
    Image sheet;
    int tile_w = 0, tile_h = 0, cols = 0;
    if (o.sheet_cols > 0 && !o.bench) {
        SpriteGenerator probe;
        probe.generate(o.seeds[0], o.params);
        Image tile;
        render(probe, o, tile);
        tile_w = tile.width;
        tile_h = tile.height;
        cols = static_cast<int>(std::min<std::size_t>(o.sheet_cols, n));
        const std::size_t rows = (n + cols - 1) / cols;
        if (static_cast<double>(tile_w) * cols * tile_h * rows * 4 > 2e9) die("sheet would exceed 2 GB");
        sheet.resize(tile_w * cols, static_cast<int>(tile_h * rows));
    }

    std::vector<std::string> names(n);
    std::atomic<std::size_t> next{0};
    std::atomic<bool> io_error{false};
    std::atomic<uint64_t> checksum{0};
    std::atomic<uint64_t> digest{0};  // order/thread independent: sum of per-sprite hashes

    auto worker = [&] {
        SpriteGenerator gen;
        Image img;
        uint64_t local_sum = 0, local_digest = 0;
        for (;;) {
            // grab small batches to keep contention negligible
            const std::size_t begin = next.fetch_add(16, std::memory_order_relaxed);
            if (begin >= n) break;
            const std::size_t end = std::min(n, begin + 16);
            for (std::size_t i = begin; i < end; ++i) {
                gen.generate(o.seeds[i], o.params);
                names[i] = gen.name();
                render(gen, o, img);
                if (o.bench) {
                    local_sum += img.rgba[img.rgba.size() / 2];  // legacy checksum
                    local_digest += mix64(image_hash(img) ^ (i * 0x9E3779B97F4A7C15ULL));
                } else if (o.sheet_cols > 0) {
                    blit(sheet, img, static_cast<int>(i % cols) * tile_w,
                         static_cast<int>(i / cols) * tile_h);
                } else {
                    const fs::path file = fs::path(o.out_dir) / (std::to_string(o.seeds[i]) + ".png");
                    if (!write_png(file.string(), img, o.png_level)) io_error = true;
                }
            }
        }
        checksum += local_sum;
        digest += local_digest;
    };

    const auto t0 = std::chrono::steady_clock::now();
    std::vector<std::thread> pool;
    for (unsigned t = 1; t < o.threads; ++t) pool.emplace_back(worker);
    worker();
    for (auto& t : pool) t.join();

    if (o.sheet_cols > 0 && !o.bench) {
        const fs::path file = fs::path(o.out_dir) / "sheet.png";
        if (!write_png(file.string(), sheet, o.png_level)) io_error = true;
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

    if (io_error) die("failed to write output files");

    if (o.bench) {
        std::printf("%zu sprites (%dx%d) in %.3f s on %u thread(s): %.0f sprites/s, %.2f us/sprite/thread"
                    " [noise kernel: %s, checksum %llu, digest %016llx]\n",
                    n, o.params.width, o.params.height, secs, o.threads, n / secs,
                    secs * 1e6 * o.threads / n, osn_simd_enabled() ? "AVX-512" : "scalar",
                    static_cast<unsigned long long>(checksum.load()),
                    static_cast<unsigned long long>(digest.load()));
        return 0;
    }

    std::ofstream manifest(fs::path(o.out_dir) / "manifest.tsv");
    manifest << "seed\tname\tfile\n";
    for (std::size_t i = 0; i < n; ++i) {
        const std::string file = o.sheet_cols > 0
                                     ? "sheet.png#" + std::to_string(i % cols) + "," + std::to_string(i / cols)
                                     : std::to_string(o.seeds[i]) + ".png";
        manifest << o.seeds[i] << '\t' << names[i] << '\t' << file << '\n';
        if (!o.quiet && n <= 64) std::printf("%llu\t%s\n", static_cast<unsigned long long>(o.seeds[i]), names[i].c_str());
    }
    if (!o.quiet)
        std::fprintf(stderr, "wrote %zu sprite(s) to %s in %.3f s (%u threads)\n", n, o.out_dir.c_str(), secs,
                     o.threads);
    return 0;
}
