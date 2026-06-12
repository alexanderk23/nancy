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

music		incbin "music.nancy7"
		display "track size: ", /d, $-music, "b"

		display "end: ", $
		savesna "test.sna", start
