/**
 * nancy7 packer - compresses PSG register dump
 * build with: c++ -std=c++17 -Wall -Wextra -O3 -o nancy7 nancy7.cpp
 */

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <vector>

// -----------------------------------------------------------------------------
// Constants
// -----------------------------------------------------------------------------

constexpr int STREAM_COUNT = 14;
constexpr int MIN_MATCH_LENGTH = 2;
constexpr int MAX_MATCH_LENGTH = 256;
constexpr int MAX_DISTANCE = 256;

// Cost model for optimal compression:
constexpr int LITERAL_COST = 9; // Literal: 9 bits (1 flag bit + 8 data bits)
constexpr int MATCH_COST = 17; // Match: 17 bits (1 flag bit + 16 data bits: length, 256-distance)

// -----------------------------------------------------------------------------
// PSG Reader
// -----------------------------------------------------------------------------

class PSGReader {
  public:
    explicit PSGReader(const std::string &filename) {
        std::ifstream file(filename, std::ios::binary | std::ios::ate);
        if (!file) {
            throw std::runtime_error("Cannot open file: " + filename);
        }

        std::streamsize size = file.tellg();
        file.seekg(0, std::ios::beg);

        std::vector<uint8_t> buffer(size);
        if (!file.read(reinterpret_cast<char *>(buffer.data()), size)) {
            throw std::runtime_error("Cannot read file: " + filename);
        }

        if (size < 16 || buffer[0] != 'P' || buffer[1] != 'S' || buffer[2] != 'G' || buffer[3] != 0x1A) {
            throw std::runtime_error("Invalid PSG file format (bad signature): " + filename);
        }

        data_.assign(buffer.begin() + 16, buffer.end());
    }

    std::vector<std::array<uint8_t, STREAM_COUNT>> frames() const {
        std::vector<std::array<uint8_t, STREAM_COUNT>> result;
        std::array<uint8_t, STREAM_COUNT> regs{};
        bool empty = true;

        size_t pos = 0;
        while (pos < data_.size()) {
            uint8_t value = data_[pos++];
            if (value == 0xFD) {
                break;
            } else if (value == 0xFF) {
                if (!empty) {
                    result.push_back(regs);
                    regs[13] = 0x00;
                }
            } else if (value == 0xFE) {
                if (pos >= data_.size())
                    break;
                uint8_t delay = 4 * data_[pos++];
                for (int i = 0; i < delay; ++i) {
                    result.push_back(regs);
                    regs[13] = 0x00;
                }
            } else if (value <= 13) {
                if (pos >= data_.size())
                    break;
                auto d = data_[pos++];
                if (value == 13) {
                    d &= 0x0f;
                    switch (d & 0b1100) {
                    case 0b0000:
                        d = 0b1001;
                        break;
                    case 0b0100:
                        d = 0b1111;
                        break;
                    }
                }
                regs[value] = d;
                empty = false;
            }
        }

        if (!empty) {
            result.push_back(regs);
        }

        return result;
    }

  private:
    std::vector<uint8_t> data_;
};

// -----------------------------------------------------------------------------
// LZ77 Compression
// -----------------------------------------------------------------------------

struct Token {
    bool is_match;
    uint8_t literal;
    int match_len;
    int match_dist;

    static Token make_literal(uint8_t value) { return Token{false, value, 0, 0}; }
    static Token make_match(int len, int dist) { return Token{true, 0, len, dist}; }
};

int length_of_match(const std::vector<uint8_t> &data, int left, int right, int limit) {
    int length = 0;
    while (left < right && right < static_cast<int>(data.size()) && data[left] == data[right] && length < limit) {
        ++length;
        ++left;
        ++right;
    }
    return length;
}

std::vector<std::pair<int, int>> find_all_matches(const std::vector<uint8_t> &data, int position, int limit,
                                                  int max_distance) {
    std::vector<std::pair<int, int>> matches;
    int i = std::max(0, position - max_distance);

    while (i < position) {
        int back_len = length_of_match(data, i, position, limit);
        if (back_len >= MIN_MATCH_LENGTH) {
            int distance = position - i;
            matches.emplace_back(back_len, distance);
        }
        ++i;
    }

    return matches;
}

std::vector<Token> compress(const std::vector<uint8_t> &data, int max_match_length, int max_distance) {
    int size = static_cast<int>(data.size());
    int limit = max_match_length;

    const int INF = std::numeric_limits<int>::max();
    std::vector<int> dp(size + 1, INF);
    std::vector<std::optional<Token>> choice(size + 1);
    dp[size] = 0;

    for (int i = size - 1; i >= 0; --i) {
        // emit literal
        int cost_literal = LITERAL_COST + dp[i + 1];
        if (cost_literal < dp[i]) {
            dp[i] = cost_literal;
            choice[i] = Token::make_literal(data[i]);
        }

        // emit match (try all lengths)
        auto matches = find_all_matches(data, i, limit, max_distance);
        for (const auto &[match_len, match_dist] : matches) {
            int clamped_len = std::min(match_len, max_match_length);
            int cost_match = MATCH_COST + dp[i + clamped_len];
            if (cost_match < dp[i]) {
                dp[i] = cost_match;
                choice[i] = Token::make_match(clamped_len, match_dist);
            }
        }
    }

    std::vector<Token> result;
    int i = 0;
    while (i < size) {
        result.push_back(choice[i].value());
        i += choice[i]->is_match ? choice[i]->match_len : 1;
    }

    return result;
}

// -----------------------------------------------------------------------------
// Packing (bit encoding + interleaving)
// -----------------------------------------------------------------------------

struct RegisterData {
    std::vector<uint8_t> data;
    std::vector<Token> packed_data;
};

class StreamInterleaver {
  public:
    StreamInterleaver(const PSGReader &source, int stream_count = STREAM_COUNT)
        : source_(source), regs_(stream_count), frame_count_(0) {}

    void read_frames() {
        auto frames = source_.frames();
        for (const auto &frame : frames) {
            for (int n = 0; n < STREAM_COUNT; ++n) {
                regs_[n].data.push_back(frame[n]);
            }
            ++frame_count_;
        }
        if (!regs_[13].data.empty()) {
            regs_[13].data.back() |= 0b10000000;
        }
    }

    void pack_regs() {
        for (auto &reg : regs_) {
            reg.packed_data = compress(reg.data, MAX_MATCH_LENGTH, MAX_DISTANCE);
        }
    }

    std::vector<uint8_t> process() {
        std::vector<uint8_t> result;

        read_frames();
        std::printf("Frame count: %u\n", frame_count_);

        // Store frame count (little-endian)
        // result.push_back(frame_count_ & 0xFF);
        // result.push_back((frame_count_ >> 8) & 0xFF);

        pack_regs();

        // Create stream lists for each register
        std::vector<std::vector<Token>> streams;
        streams.reserve(regs_.size());

        for (auto it = regs_.begin(); it != regs_.end(); ++it) {
            streams.push_back(it->packed_data);
        }

        std::vector<int> ctrs(regs_.size(), 0);
        std::vector<uint8_t> chunk;
        uint8_t acc = 0;
        int ctr = 0;

        for (int frames = 0; frames < frame_count_; ++frames) {
            for (size_t n = 0; n < streams.size(); ++n) {
                if (ctrs[n] > 0) {
                    --ctrs[n];
                    continue;
                }

                Token token = streams[n].front();
                streams[n].erase(streams[n].begin());

                acc <<= 1;
                if (token.is_match) {
                    acc |= 1; // encode match in flags as 1
                    ctrs[n] = token.match_len - 1;
                    chunk.push_back(static_cast<uint8_t>(token.match_len));
                    chunk.push_back(static_cast<uint8_t>(256 - token.match_dist));
                } else {
                    chunk.push_back(token.literal);
                }

                if (++ctr == 8) {
                    result.push_back(acc);
                    result.insert(result.end(), chunk.begin(), chunk.end());
                    acc = 0;
                    ctr = 0;
                    chunk.clear();
                }
            }
        }

        if (!chunk.empty()) {
            acc <<= 8 - ctr;
            result.push_back(acc);
            result.insert(result.end(), chunk.begin(), chunk.end());
        }

        return result;
    }

  private:
    const PSGReader &source_;
    std::vector<RegisterData> regs_;
    int frame_count_;
};

// -----------------------------------------------------------------------------
// Main entry point
// -----------------------------------------------------------------------------

void process(const std::string &fname_src, const std::string &fname_dst) {
    std::printf("Packing %s -> %s\n", fname_src.c_str(), fname_dst.c_str());

    PSGReader reader(fname_src);
    std::ifstream file(fname_src, std::ios::binary | std::ios::ate);
    std::streamsize fsize = file.tellg();

    std::ofstream out(fname_dst, std::ios::binary);
    if (!out) {
        throw std::runtime_error("Cannot open output file: " + fname_dst);
    }

    StreamInterleaver interleaver(reader, STREAM_COUNT);
    auto result = interleaver.process();
    std::streamsize ofsize = result.size();
    double ratio = static_cast<double>(fsize) / ofsize;

    out.write(reinterpret_cast<const char *>(result.data()), result.size());

    std::printf("Done: %zub -> %zub (%.1f%%, %.1fx)\n", fsize, ofsize, 100.0 / ratio, ratio);
}

void print_usage(const char *prog_name) {
    std::printf("Usage: %s <infile> [outfile]\n\n", prog_name);
    std::printf("Pack PSG register dump to nancy7 format.\n\n");
    std::printf("Arguments:\n");
    std::printf("  infile    Source PSG file\n");
    std::printf("  outfile   Destination file (optional, defaults to <infile>.nancy7)\n\n");
}

int main(int argc, char *argv[]) {
    std::string infile;
    std::string outfile;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            print_usage(argv[0]);
            return 0;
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
        size_t dot_pos = infile.rfind('.');
        if (dot_pos != std::string::npos) {
            outfile = infile.substr(0, dot_pos) + ".nancy7";
        } else {
            outfile = infile + ".nancy7";
        }
    }

    try {
        process(infile, outfile);
    } catch (const std::exception &e) {
        std::fprintf(stderr, "Error: %s\n", e.what());
        return 1;
    }

    return 0;
}
