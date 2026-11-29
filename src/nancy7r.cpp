/**
 * nancy7r packer - compresses PSG register dump
 * with rep0 match: compresses a bit better, unpacks a bit slower
 * build with: c++ -std=c++17 -Wall -Wextra -O3 -o nancy7r nancy7r.cpp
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
constexpr int MATCH_COST = 18; // Match: 18 bits (2 flag bits + 16 data bits: length, 256-distance)
constexpr int REP_COST = 10; // rep0 match: 10 bits (2 flag bits + 8 data bits: length, distance reused)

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
    bool is_rep; // match only: distance is the stream's previous match distance
    uint8_t literal;
    int match_len;
    int match_dist;

    static Token make_literal(uint8_t value) { return Token{false, false, value, 0, 0}; }
    static Token make_match(int len, int dist) { return Token{true, false, 0, len, dist}; }
    static Token make_rep(int len, int dist) { return Token{true, true, 0, len, dist}; }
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

// The decoder keeps one hidden piece of state per stream: the distance of its last match
// (the match_pos slot, reused by rep0 tokens and left alone by literals). So the parse is a
// shortest path over (position, last distance) instead of just position.
constexpr int STATE_COUNT = MAX_DISTANCE + 1; // 0 = no match yet, 1..256 = distance

struct Step {
    uint8_t kind; // 0 = literal, 1 = match with distance, 2 = rep0
    uint16_t len;
};

std::vector<Token> compress(const std::vector<uint8_t> &data, int max_match_length, int max_distance) {
    int size = static_cast<int>(data.size());
    const int INF = std::numeric_limits<int>::max() / 2;

    std::vector<int> cost((size + 1) * STATE_COUNT, INF);
    std::vector<Step> step((size + 1) * STATE_COUNT);
    std::vector<int> best_state(size + 1, 0); // argmin over states at each position, for reconstruction

    cost[0] = 0;

    for (int i = 0; i < size; ++i) {
        const int *cur = &cost[i * STATE_COUNT];
        int *next = &cost[(i + 1) * STATE_COUNT];

        int min_cost = INF;
        int min_state = 0;
        for (int d = 0; d < STATE_COUNT; ++d) {
            if (cur[d] < min_cost) {
                min_cost = cur[d];
                min_state = d;
            }
        }
        best_state[i] = min_state;

        for (int d = 0; d < STATE_COUNT; ++d) {
            if (cur[d] >= INF) {
                continue;
            }
            int c = cur[d] + LITERAL_COST;
            if (c < next[d]) {
                next[d] = c;
                step[(i + 1) * STATE_COUNT + d] = Step{0, 1};
            }
        }

        for (const auto &[match_len, match_dist] : find_all_matches(data, i, max_match_length, max_distance)) {
            int len = std::min(match_len, max_match_length);
            int *target = &cost[(i + len) * STATE_COUNT + match_dist];

            // plain match: the distance byte follows, so the state becomes match_dist
            int plain = min_cost + MATCH_COST;
            if (plain < *target) {
                *target = plain;
                step[(i + len) * STATE_COUNT + match_dist] = Step{1, static_cast<uint16_t>(len)};
            }

            // rep0: only reachable when this distance is already the stream's current one
            if (cur[match_dist] < INF) {
                int rep = cur[match_dist] + REP_COST;
                if (rep < *target) {
                    *target = rep;
                    step[(i + len) * STATE_COUNT + match_dist] = Step{2, static_cast<uint16_t>(len)};
                }
            }
        }
    }

    int state = 0;
    int total = INF;
    for (int d = 0; d < STATE_COUNT; ++d) {
        if (cost[size * STATE_COUNT + d] < total) {
            total = cost[size * STATE_COUNT + d];
            state = d;
        }
    }

    std::vector<Token> result;
    for (int i = size; i > 0;) {
        const Step &s = step[i * STATE_COUNT + state];
        if (s.kind == 0) {
            result.push_back(Token::make_literal(data[i - 1]));
            --i;
        } else if (s.kind == 2) {
            result.push_back(Token::make_rep(s.len, state));
            i -= s.len;
        } else {
            result.push_back(Token::make_match(s.len, state));
            i -= s.len;
            state = best_state[i];
        }
    }
    std::reverse(result.begin(), result.end());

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
        int ctr = 0; // bits used in acc

        auto flush = [&] {
            result.push_back(acc);
            result.insert(result.end(), chunk.begin(), chunk.end());
            acc = 0;
            ctr = 0;
            chunk.clear();
        };

        for (int frames = 0; frames < frame_count_; ++frames) {
            for (size_t n = 0; n < streams.size(); ++n) {
                if (ctrs[n] > 0) {
                    --ctrs[n];
                    continue;
                }

                Token token = streams[n].front();
                streams[n].erase(streams[n].begin());

                acc <<= 1;
                acc |= token.is_match ? 1 : 0;
                ++ctr;
                bool flush_after_payload = false;

                if (token.is_match) {
                    if (ctr == 8) {
                        // the match bit ends this flag byte; the type bit opens the next one
                        flush();
                    }
                    acc <<= 1;
                    acc |= token.is_rep ? 0 : 1; // 1 = distance follows, 0 = reuse the last one
                    ++ctr;
                    flush_after_payload = (ctr == 8);

                    ctrs[n] = token.match_len - 1;
                    chunk.push_back(static_cast<uint8_t>(token.match_len));
                    if (!token.is_rep) {
                        chunk.push_back(static_cast<uint8_t>(256 - token.match_dist));
                    }
                } else {
                    flush_after_payload = (ctr == 8);
                    chunk.push_back(token.literal);
                }

                if (flush_after_payload) {
                    flush();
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
    std::printf("Pack PSG register dump to nancy7r format.\n\n");
    std::printf("Arguments:\n");
    std::printf("  infile    Source PSG file\n");
    std::printf("  outfile   Destination file (optional, defaults to <infile>.nancy7r)\n\n");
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
            outfile = infile.substr(0, dot_pos) + ".nancy7r";
        } else {
            outfile = infile + ".nancy7r";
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
