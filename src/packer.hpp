#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

constexpr int STREAM_COUNT = 14;
constexpr int MIN_MATCH_LENGTH = 2;
constexpr int MAX_MATCH_LENGTH = 256;
constexpr int MAX_DISTANCE = 256;

class PSGReader {
  public:
    explicit PSGReader(const std::string &filename);

    std::vector<std::array<uint8_t, STREAM_COUNT>> frames() const;

  private:
    std::vector<uint8_t> data_;
};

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

int length_of_match(const std::vector<uint8_t> &data, int left, int right, int limit);
std::vector<std::pair<int, int>> find_all_matches(const std::vector<uint8_t> &data, int position, int limit,
                                                  int max_distance);

using Compressor = std::vector<Token> (*)(const std::vector<uint8_t> &, int, int);

// Reads the PSG file, compresses it with the given compressor and returns the packed bytes.
std::vector<uint8_t> pack_psg(const std::string &filename, Compressor compress, bool rep0);

std::vector<uint8_t> pack_plain(const std::string &filename);
std::vector<uint8_t> pack_rep0(const std::string &filename);
