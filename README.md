# nancy7

A PSG (AY-3-8910 register dump) music packer and a matching Z80 playback routine
for the ZX Spectrum.

The PSG file is split into 14 per-register streams, each compressed with LZ77
(length/distance within a 256-byte window), then the streams are interleaved so
the player reads one byte per register per frame. `nancy7` uses plain matches;
`--rep0` adds a `rep0` match (reuse the previous distance) for a smaller file at
a slightly slower unpack.

## Build

Requires a C++17 compiler and [sjasmplus](https://github.com/z00m128/sjasmplus).

```
make            # builds nancy7 and test snapshots
make clean
```

## Packing

```
./nancy7 music.psg               # -> music.nancy7
./nancy7 --rep0 music.psg        # -> music.nancy7r
./nancy7 --rep0 music.psg out    # explicit output name
```

Each stream has one flag bit per token in a shared flag byte
(1 = match, 0 = literal); a match is followed by its length and `256 - distance`,
a literal by its byte. `--rep0` adds a second flag bit per match: 1 = distance
follows, 0 = reuse the previous distance.

## Playback

`z80/nancy7.asm` is the player. Before including it, define where its ring
buffers live (default `$4000`, 14 × 256 bytes plus 28 bytes of vars):

```
define NANCY_RBUFS_ADDR $6000
define NANCY_ENABLE_LOOP        ; optional: restart instead of stopping
define NANCY_ENABLE_REP0        ; optional: selects the `rep0` variant (`nancy7 --rep0`)
include "nancy7.asm"
```

Then:

```
ld hl, packed_data
call nancy.init

; once per frame (e.g. from your interrupt / main loop):
call nancy.play
```

## Example

`z80/test_nancy7.asm` assembles a minimal 128K snapshot that loops
`z80/music.nancy7`; `make` builds `test_nancy7.sna` and `test_nancy7r.sna`.

## Layout

```
src/main.cpp         command line entry point
src/packer.hpp       shared types and declarations
src/packer.cpp       PSG reader, match search, bit encoding
src/nancy7.cpp       plain-match compressor
src/nancy7r.cpp      rep0-match compressor
z80/nancy7.asm       Z80 player
z80/test_nancy7.asm  test harness / snapshot builder
z80/music.psg        sample track (insert coin to your witcher by n1k-o 27.11.2026)
```

## Some numbers

Keep in mind that `nancy` requires an additional 3.6K of memory (not included in the stated size)
and is slower than the other players.

| File | Original | PSG dump | PSGpack[^1] | psg_pack[^2] | nancy5 | nancy7 | nancy7r |
|---|---:|---:|---:|---:|---:|---:|---:|
| 01 Klav - Satisfaction5 (1994).stc | 1898 | 84461 | 15094 | 10809 | 4547 | 4502 | **4149** |
| 02 Mic - Second comming (1997).stp | 7197 | 167613 | 64737 | 32345 | 17634 | 17623 | **16867** |
| 03 Joe - Forever (main theme) (1998).pt2 | 5676 | 94357 | 18212 | 11931 | 8405 | 8394 | **8026** |
| 04 Igoval - ZX-SOS (1998).asc | 7629 | 67039 | 21274 | 12916 | 7339 | 7267 | **7124** |
| 05 Sauron - Jam (main theme) (1999).ftc | 3348 | 44319 | 10051 | **4071** | 4786 | 4767 | 4637 |
| 06 MmcM - BitFants (2000).pt3 | 5738 | 71634 | 15458 | 8650 | 7743 | 7734 | **7403** |
| 07 Baze, Oisee - Ive seen my future face (2001).pt3 | 6764 | 65877 | 21538 | 16384 | 8164 | 8103 | **7881** |
| 08 D-Juice - love you (summermilk) (2000).pt3 | 5040 | 75397 | 21326 | 10062 | 8640 | 8633 | **8192** |
| 09 fatalsnipe - Kick Da Break (2002).pt2 | 11637 | 100221 | 32008 | 21717 | 11395 | 11387 | **11198** |
| 10 Sairoos - Inbetween (2002).psc | 10048 | 90245 | 22606 | 11274 | 8479 | 8448 | **7902** |
| 11 Yerzmyey - NEW SOUND (2003).stc | 5261 | 57091 | 15808 | 12030 | 9441 | 9347 | **9239** |
| 12 Ahim - R (2004).pt3 | 4947 | 73588 | 15414 | 8902 | 7166 | 7150 | **6994** |
| 13 Gasman - Six Miles High (2005).stc | 4149 | 66135 | 18222 | 10537 | 8029 | **8009** | 8011 |
| 14 luchibobra - Emo (2006).pt3 | 6876 | 52165 | 17809 | 14170 | 11349 | 11346 | **11018** |
| 15 fatalsnipe - machined (2007).pt2 | 5339 | 70629 | 14644 | 9536 | 6411 | 6358 | **5990** |
| 16 Aki - Micro (2014).sqt | 4462 | 52723 | 15387 | 8716 | 5555 | 5476 | **5352** |
| 17 nq - across the edge final (2016).pt3 | 20427 | 138405 | 59422 | **31685** | 31956 | 31949 | 31802 |
| 18 nq - break space final (2016).pt3 | 12487 | 157905 | 44989 | 20897 | 20629 | 20525 | **20444** |
| 19 nq - deadline funk (2017).pt3 | 11509 | 72091 | 21769 | **15066** | 18549 | 18543 | 18654 |
| 20 nq - multiLove (2017).pt3 | 14302 | 78727 | 37502 | 26314 | 21210 | **21198** | 21363 |
| 21 nq - insert coin to your witcher.pt3 | 4704 | 25543 | 14307 | 9049 | 4344 | 4330 | **4223** |
| 22 fatalsnipe - Fight 4 the lite (2017).pt3 | 5751 | 74979 | 12637 | 7212 | 5732 | 5707 | **5465** |
| 24 nq - lmao (2018).pt3 | 8676 | 88893 | 28749 | 20556 | **19588** | 19619 | 19703 |
| 26 djnzx48 - Bean Brothers in-game (2018).pt3 | 14537 | 121059 | 43373 | 30675 | 24482 | 24459 | **24042** |
| 29 nq - tiratok (2019).pt3 | 18324 | 142237 | 53002 | **28517** | 28574 | 28558 | 28663 |
| 30 nq - gabba (2019).pt3 | 21670 | 149704 | 31604 | 12225 | 9664 | 9655 | **9235** |

[^1]: [**TBK PSG Packer**](https://forum.tslabs.info/viewtopic.php?f=9&t=383) by **psndcj^tbk**.
[^2]: [**psg_compressor**](https://github.com/vasilenkoroman/psg_compressor) by **Physic**, max compression level (**-5**).
