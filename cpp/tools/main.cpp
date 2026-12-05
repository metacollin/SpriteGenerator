// spritegen: command line front end for the sprite generator.
//
// Generates sprites for a range of seeds in parallel (one Exporter per
// thread) and writes them as PNG/GIF/APNG/JSON files, or packs them into one
// sprite sheet.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "cli_options.hpp"
#include "spritegen/export.hpp"
#include "spritegen/noise.hpp"
#include "spritegen/png.hpp"
#include "spritegen/rng.hpp"

namespace fs = std::filesystem;
using namespace spritegen;

int main(int argc, char** argv) {
    const CliOptions o = parse_cli(argc, argv);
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
        Exporter probe;
        ExportOutput tile;
        if (!probe.run(o.seeds[0], o.spec, tile, false)) die("rendering failed");
        tile_w = tile.tile.width;
        tile_h = tile.tile.height;
        cols = static_cast<int>(std::min<std::size_t>(o.sheet_cols, n));
        const std::size_t rows = (n + cols - 1) / cols;
        if (static_cast<double>(tile_w) * cols * tile_h * rows * 4 > 2e9) die("sheet would exceed 2 GB");
        sheet.resize(tile_w * cols, static_cast<int>(tile_h * rows));
    }

    std::vector<std::string> names(n), first_ext(n);
    std::atomic<std::size_t> next{0};
    std::atomic<bool> failed{false};
    std::atomic<uint64_t> checksum{0};
    std::atomic<uint64_t> digest{0};  // order/thread independent: sum of per-sprite hashes
    const bool want_files = !o.bench && o.sheet_cols == 0;

    auto worker = [&] {
        Exporter exporter;
        ExportOutput out;
        uint64_t local_sum = 0, local_digest = 0;
        for (;;) {
            // grab small batches to keep contention negligible
            const std::size_t begin = next.fetch_add(16, std::memory_order_relaxed);
            if (begin >= n) break;
            const std::size_t end = std::min(n, begin + 16);
            for (std::size_t i = begin; i < end; ++i) {
                if (!exporter.run(o.seeds[i], o.spec, out, want_files)) {
                    failed = true;
                    continue;
                }
                names[i] = out.name;
                if (o.bench) {
                    local_sum += out.tile.rgba[out.tile.rgba.size() / 2];  // legacy checksum
                    local_digest += mix64(out.digest ^ (i * 0x9E3779B97F4A7C15ULL));
                } else if (o.sheet_cols > 0) {
                    if (out.tile.width != tile_w || out.tile.height != tile_h) {
                        failed = true;
                        continue;
                    }
                    blit(sheet, out.tile, static_cast<int>(i % cols) * tile_w, static_cast<int>(i / cols) * tile_h);
                } else {
                    const std::string base = std::to_string(o.seeds[i]);
                    for (const OutputFile& f : out.files)
                        if (!write_file((fs::path(o.out_dir) / (base + f.ext)).string(), f.bytes)) failed = true;
                    if (!out.files.empty()) first_ext[i] = out.files.front().ext;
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
        if (!write_png(file.string(), sheet, o.spec.png_level)) failed = true;
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

    if (failed) die("failed to render or write output files");

    if (o.bench) {
        std::printf("%zu sprites (%dx%d) in %.3f s on %u thread(s): %.0f sprites/s, %.2f us/sprite/thread"
                    " [noise kernel: %s, checksum %llu, digest %016llx]\n",
                    n, o.spec.params.width, o.spec.params.height, secs, o.threads, n / secs,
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
                                     : std::to_string(o.seeds[i]) + first_ext[i];
        manifest << o.seeds[i] << '\t' << names[i] << '\t' << file << '\n';
        if (!o.quiet && n <= 64) std::printf("%llu\t%s\n", static_cast<unsigned long long>(o.seeds[i]), names[i].c_str());
    }
    if (!o.quiet)
        std::fprintf(stderr, "wrote %zu sprite(s) to %s in %.3f s (%u threads)\n", n, o.out_dir.c_str(), secs,
                     o.threads);
    return 0;
}
