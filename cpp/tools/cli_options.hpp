// Command line options of the spritegen tool.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "spritegen/export.hpp"

struct CliOptions {
    spritegen::ExportSpec spec;
    std::vector<uint64_t> seeds;
    std::string out_dir = "sprites";
    int sheet_cols = 0;  // > 0: pack everything into one sheet
    unsigned threads = 0;
    bool bench = false;
    bool quiet = false;
};

// Parses argv; prints usage / errors and exits on invalid input.
CliOptions parse_cli(int argc, char** argv);
void print_usage(FILE* f);
[[noreturn]] void die(const std::string& msg);
