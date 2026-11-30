/**
 * nancy7 packer - compresses PSG register dump
 * https://github.com/alexanderk23/nancy
 */

#include "packer.hpp"

#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>

void process(const std::string &fname_src, const std::string &fname_dst, bool rep0) {
    std::printf("Packing %s -> %s\n", fname_src.c_str(), fname_dst.c_str());

    std::ifstream file(fname_src, std::ios::binary | std::ios::ate);
    std::streamsize fsize = file.tellg();

    std::ofstream out(fname_dst, std::ios::binary);
    if (!out) {
        throw std::runtime_error("Cannot open output file: " + fname_dst);
    }

    auto result = rep0 ? pack_rep0(fname_src) : pack_plain(fname_src);
    std::streamsize ofsize = result.size();
    double ratio = static_cast<double>(fsize) / ofsize;

    out.write(reinterpret_cast<const char *>(result.data()), result.size());

    std::printf("Done: %zub -> %zub (%.1f%%, %.1fx)\n", fsize, ofsize, 100.0 / ratio, ratio);
}

void print_usage(const char *prog_name) {
    std::printf("Usage: %s [--rep0] <infile> [outfile]\n\n", prog_name);
    std::printf("Pack PSG register dump to nancy7 format.\n\n");
    std::printf("Options:\n");
    std::printf("  --rep0    Use rep0 matches (smaller file, slower to unpack)\n\n");
    std::printf("Arguments:\n");
    std::printf("  infile    Source PSG file\n");
    std::printf("  outfile   Destination file (optional, defaults to <infile>.nancy7 or .nancy7r with --rep0)\n\n");
}

int main(int argc, char *argv[]) {
    std::string infile;
    std::string outfile;
    bool rep0 = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            print_usage(argv[0]);
            return 0;
        } else if (arg == "--rep0") {
            rep0 = true;
        } else if (infile.empty()) {
            infile = arg;
        } else if (outfile.empty()) {
            outfile = arg;
        }
    }

    if (infile.empty()) {
        print_usage(argv[0]);
        return 1;
    }

    if (outfile.empty()) {
        const char *ext = rep0 ? ".nancy7r" : ".nancy7";
        size_t dot_pos = infile.rfind('.');
        if (dot_pos != std::string::npos) {
            outfile = infile.substr(0, dot_pos) + ext;
        } else {
            outfile = infile + ext;
        }
    }

    try {
        process(infile, outfile, rep0);
    } catch (const std::exception &e) {
        std::fprintf(stderr, "Error: %s\n", e.what());
        return 1;
    }

    return 0;
}
