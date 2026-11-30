#include "packer.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <stdexcept>

// -----------------------------------------------------------------------------
// PSG Reader
// -----------------------------------------------------------------------------

PSGReader::PSGReader(const std::string &filename) {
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

std::vector<std::array<uint8_t, STREAM_COUNT>> PSGReader::frames() const {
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

// -----------------------------------------------------------------------------
// Match search
// -----------------------------------------------------------------------------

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

// -----------------------------------------------------------------------------
// Packing (bit encoding + interleaving)
// -----------------------------------------------------------------------------

namespace {

struct RegisterData {
    std::vector<uint8_t> data;
    std::vector<Token> packed_data;
};

class StreamInterleaver {
  public:
    StreamInterleaver(const PSGReader &source, bool rep0) : source_(source), regs_(STREAM_COUNT), frame_count_(0), rep0_(rep0) {}

    std::vector<uint8_t> process(Compressor compress) {
        read_frames();
        std::printf("Frame count: %u\n", frame_count_);

        pack_regs(compress);

        std::vector<std::vector<Token>> streams;
        streams.reserve(regs_.size());
        for (const auto &reg : regs_) {
            streams.push_back(reg.packed_data);
        }

        std::vector<int> ctrs(regs_.size(), 0);
        std::vector<uint8_t> chunk;
        std::vector<uint8_t> result;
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
                    if (rep0_) {
                        if (ctr == 8) {
                            // the match bit ends this flag byte; the type bit opens the next one
                            flush();
                        }
                        acc <<= 1;
                        acc |= token.is_rep ? 0 : 1; // 1 = distance follows, 0 = reuse the last one
                        ++ctr;
                        flush_after_payload = (ctr == 8);
                    }

                    ctrs[n] = token.match_len - 1;
                    chunk.push_back(static_cast<uint8_t>(token.match_len));
                    if (!rep0_ || !token.is_rep) {
                        chunk.push_back(static_cast<uint8_t>(256 - token.match_dist));
                    }

                    if (!rep0_) {
                        flush_after_payload = (ctr == 8);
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

    void pack_regs(Compressor compress) {
        for (auto &reg : regs_) {
            reg.packed_data = compress(reg.data, MAX_MATCH_LENGTH, MAX_DISTANCE);
        }
    }

    const PSGReader &source_;
    std::vector<RegisterData> regs_;
    int frame_count_;
    bool rep0_;
};

} // namespace

std::vector<uint8_t> pack_psg(const std::string &filename, Compressor compress, bool rep0) {
    PSGReader reader(filename);
    StreamInterleaver interleaver(reader, rep0);
    return interleaver.process(compress);
}
