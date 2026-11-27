		device zxspectrum128

;		define NANCY_RBUFS_ADDR $6000
		define NANCY_ENABLE_LOOP

		org $8000
start		ld sp, $7fff

		ld hl, music
		call nancy.init

		ei
loop		halt

		ld bc, 653
pause		dec bc: ld a, b: or c: jr nz, pause

		ld a, 4: out ($fe), a
		call nancy.play
		ld a, 7: out ($fe), a
		jr loop

		include "nancy7.asm"

		ifndef NANCY_ENABLE_REP0
music		incbin "music.nancy7"
		savesna "test_nancy7.sna", start
		else
music		incbin "music.nancy7r"
		savesna "test_nancy7r.sna", start
		endif

		display "track size: ", /d, $-music, "b"
