#include "packer.hpp"

#include <algorithm>
#include <limits>
#include <optional>

// Cost model for optimal compression:
constexpr int LITERAL_COST = 9; // Literal: 9 bits (1 flag bit + 8 data bits)
constexpr int MATCH_COST = 17;  // Match: 17 bits (1 flag bit + 16 data bits: length, 256-distance)

namespace {

std::vector<Token> compress_plain(const std::vector<uint8_t> &data, int max_match_length, int max_distance) {
    int size = static_cast<int>(data.size());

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
        for (const auto &[match_len, match_dist] : find_all_matches(data, i, max_match_length, max_distance)) {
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

} // namespace

std::vector<uint8_t> pack_plain(const std::string &filename) {
    return pack_psg(filename, compress_plain, false);
}
