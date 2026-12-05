// Minimal test harness shared by all test suites (one binary, one CTest entry
// per suite):
//
//   spritegen_tests                 run every suite
//   spritegen_tests <suite> [...]   run the named suites
//   spritegen_tests golden --print  print the golden table instead of checking
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace sgtest {

inline int& failures() {
    static int f = 0;
    return f;
}

// --print: suites that own golden data print it instead of checking it.
inline bool& print_mode() {
    static bool p = false;
    return p;
}

struct Suite {
    const char* name;
    void (*fn)();
};

inline std::vector<Suite>& suites() {
    static std::vector<Suite> s;
    return s;
}

struct Register {
    Register(const char* name, void (*fn)()) { suites().push_back(Suite{name, fn}); }
};

inline uint64_t fnv64(const void* data, std::size_t n, uint64_t h = 1469598103934665603ULL) {
    const auto* p = static_cast<const uint8_t*>(data);
    for (std::size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 1099511628211ULL;
    return h;
}

inline uint64_t fnv64(const std::string& s, uint64_t h = 1469598103934665603ULL) {
    return fnv64(s.data(), s.size(), h);
}

}  // namespace sgtest

#define SG_CAT2(a, b) a##b
#define SG_CAT(a, b) SG_CAT2(a, b)

// Defines and registers a test suite: TEST_SUITE(name) { ... CHECK(...); }
#define TEST_SUITE(name)                                                  \
    static void SG_CAT(sg_suite_, name)();                               \
    static ::sgtest::Register SG_CAT(sg_reg_, name)(#name, &SG_CAT(sg_suite_, name)); \
    static void SG_CAT(sg_suite_, name)()

#define CHECK(cond, ...)                                                  \
    do {                                                                  \
        if (!(cond)) {                                                    \
            ++::sgtest::failures();                                       \
            std::fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);     \
            std::fprintf(stderr, __VA_ARGS__);                            \
            std::fprintf(stderr, "\n");                                   \
        }                                                                 \
    } while (0)
