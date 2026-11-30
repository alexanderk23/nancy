CXX ?= c++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -O3
SJASMPLUS ?= sjasmplus --nologo --msg=war --syntax=F

.PHONY: all clean

BIN = nancy7 test_nancy7.sna test_nancy7r.sna
SRC = src/main.cpp src/packer.cpp src/nancy7.cpp src/nancy7r.cpp
HDR = src/packer.hpp

all: $(BIN)

nancy7: $(SRC) $(HDR)
	$(CXX) $(CXXFLAGS) $(SRC) -o $@

%.nancy7: %.psg nancy7
	./nancy7 $< $@

%.nancy7r: %.psg nancy7
	./nancy7 --rep0 $< $@

test_nancy7.sna: z80/test_nancy7.asm z80/nancy7.asm z80/music.nancy7
	$(SJASMPLUS) $<

test_nancy7r.sna: z80/test_nancy7.asm z80/nancy7.asm z80/music.nancy7r
	$(SJASMPLUS) $< -DNANCY_ENABLE_REP0

clean:
	rm -f $(BIN) nancy7r z80/music.nancy7*
