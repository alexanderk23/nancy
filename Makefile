CXX ?= c++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -O3
SJASMPLUS ?= sjasmplus --nologo --msg=war --syntax=F

.PHONY: all clean

BIN = nancy7 nancy7r test_nancy7.sna test_nancy7r.sna

all: $(BIN)

%: src/%.cpp
	$(CXX) $(CXXFLAGS) $< -o $@

%.nancy7: %.psg nancy7
	./nancy7 $< $@

%.nancy7r: %.psg nancy7r
	./nancy7r $< $@

test_nancy7.sna: z80/test_nancy7.asm z80/nancy7.asm z80/music.nancy7
	$(SJASMPLUS) $<

test_nancy7r.sna: z80/test_nancy7.asm z80/nancy7.asm z80/music.nancy7r
	$(SJASMPLUS) $< -DNANCY_ENABLE_REP0

clean:
	rm -f $(BIN) z80/music.nancy7*
