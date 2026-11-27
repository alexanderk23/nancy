# nancy7

A PSG (AY-3-8910 register dump) music packer and a matching Z80 playback routine
for the ZX Spectrum.

The PSG file is split into 14 per-register streams, each compressed with LZ77
(length/distance within a 256-byte window), then the streams are interleaved so
the player reads one byte per register per frame. `nancy7` uses plain matches;
`nancy7r` adds a `rep0` match (reuse the previous distance) for a smaller file at
a slightly slower unpack.

## Build

Requires a C++17 compiler and [sjasmplus](https://github.com/z00m128/sjasmplus).

```
make            # builds nancy7, nancy7r and test snapshots
make clean
```

## Packing

```
./nancy7  music.psg              # -> music.nancy7
./nancy7r music.psg out.nancy7r  # explicit output name
```

The output format is: 2-byte little-endian frame count, followed by interleaved
token bytes. Each stream has one flag bit per token in a shared flag byte
(1 = match, 0 = literal); a match is followed by its length and `256 - distance`,
a literal by its byte. `nancy7r` adds a second flag bit per match: 1 = distance
follows, 0 = reuse the previous distance.

## Playback

`z80/nancy7.asm` is the player. Before including it, define where its ring
buffers live (default `$4000`, 14 × 256 bytes plus 28 bytes of vars):

```
define NANCY_RBUFS_ADDR $6000   ; optional
define NANCY_ENABLE_LOOP        ; optional: restart instead of stopping
define NANCY_ENABLE_REP0        ; optional: selects the `rep0` variant (must match the packer used)
include "nancy7.asm"
```

Then:

```
ld hl, packed_data
call nancy.init

; once per frame (e.g. from your interrupt / main loop):
call nancy.play                 ; ZF set when the track has ended
```

## Example

`z80/test_nancy7.asm` assembles a minimal 128K snapshot that loops
`z80/music.nancy7`; `make` builds `test_nancy7.sna` and `test_nancy7r.sna`.

## Layout

```
src/nancy7.cpp       packer (plain matches)
src/nancy7r.cpp      packer (rep0 matches)
z80/nancy7.asm       Z80 player
z80/test_nancy7.asm  test harness / snapshot builder
z80/music.psg        sample track
```
