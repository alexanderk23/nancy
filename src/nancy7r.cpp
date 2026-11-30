#include "packer.hpp"

#include <algorithm>
#include <limits>

// Cost model for optimal compression:
constexpr int LITERAL_COST = 9; // Literal: 9 bits (1 flag bit + 8 data bits)
constexpr int MATCH_COST = 18;  // Match: 18 bits (2 flag bits + 16 data bits: length, 256-distance)
constexpr int REP_COST = 10;    // rep0 match: 10 bits (2 flag bits + 8 data bits: length, distance reused)

// The decoder keeps one hidden piece of state per stream: the distance of its last match
// (the match_pos slot, reused by rep0 tokens and left alone by literals). So the parse is a
// shortest path over (position, last distance) instead of just position.
constexpr int STATE_COUNT = MAX_DISTANCE + 1; // 0 = no match yet, 1..256 = distance

namespace {

struct Step {
    uint8_t kind; // 0 = literal, 1 = match with distance, 2 = rep0
    uint16_t len;
};

std::vector<Token> compress_rep0(const std::vector<uint8_t> &data, int max_match_length, int max_distance) {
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

} // namespace

std::vector<uint8_t> pack_rep0(const std::string &filename) {
    return pack_psg(filename, compress_rep0, true);
}
