#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>

#include "check.hpp"
#include "spritegen/noise.hpp"

int main(int argc, char** argv) {
    std::vector<std::string> wanted;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--print") == 0)
            sgtest::print_mode() = true;
        else if (std::strcmp(argv[i], "--list") == 0) {
            for (const auto& s : sgtest::suites()) std::printf("%s\n", s.name);
            return 0;
        } else
            wanted.emplace_back(argv[i]);
    }
    if (!sgtest::print_mode())
        std::fprintf(stderr, "noise kernel: %s\n", spritegen::osn_simd_enabled() ? "AVX-512" : "scalar");
    int ran = 0;
    for (const auto& s : sgtest::suites()) {
        bool run = wanted.empty();
        for (const auto& w : wanted) run |= w == s.name;
        if (!run) continue;
        const int before = sgtest::failures();
        const auto t0 = std::chrono::steady_clock::now();
        s.fn();
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        ++ran;
        if (!sgtest::print_mode())
            std::fprintf(stderr, "[%s] %s (%.2f s)\n", sgtest::failures() == before ? " ok " : "FAIL", s.name, secs);
    }
    if (ran == 0) {
        std::fprintf(stderr, "no such suite\n");
        return 2;
    }
    if (sgtest::failures()) {
        std::fprintf(stderr, "%d failure(s)\n", sgtest::failures());
        return 1;
    }
    return 0;
}
