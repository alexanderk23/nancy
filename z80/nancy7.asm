		module nancy

STREAM_COUNT	= 14
RBUFS_SIZE	= STREAM_COUNT * 256
VARS_SIZE	= STREAM_COUNT * 2 + 1
TOTAL_SIZE	= RBUFS_SIZE + VARS_SIZE

		ifndef NANCY_RBUFS_ADDR
		display "set proper ring buffers location (NANCY_RBUFS_ADDR) before use!"
		define NANCY_RBUFS_ADDR $4000
VARS		equ $5800
		else
VARS		equ NANCY_RBUFS_ADDR + RBUFS_SIZE
		endif

VARS_END	equ VARS + VARS_SIZE - 1

; -----------------------------------------------------------------------------
; Init unpacker
; In: hl -> packed dump
; -----------------------------------------------------------------------------

init		IFDEF NANCY_ENABLE_LOOP
		ld (restart.ptr), hl
		ret

restart		ld hl, 0
.ptr		equ $-2
		ld a, $80: ld (unpack_frame.token), a
		ENDIF

		ld de, unpack_frame.frames: ldi: ldi
		ld (unpack_frame.ptr), hl
		ld bc, VARS_END: ld a, $01
		ld (bc), a: dec c: dec c: jr nz, $-3

		IFNDEF NANCY_ENABLE_LOOP
		ret
		ENDIF

; -----------------------------------------------------------------------------
; Unpack and play frame
; Out: ZF is set if there are no more frames, reset otherwise
; -----------------------------------------------------------------------------
play
unpack_frame	ld hl, 0
.frames		equ $-2
		ld a, l: or h
		IFDEF NANCY_ENABLE_LOOP
		jr z, restart
		ELSE
		ret z
		ENDIF
		dec hl
		ld (.frames), hl

		exx
		ld hl, $bfff
		ld c, $fd
		ld e, $00
		exx

		ld b, HIGH NANCY_RBUFS_ADDR
.rbufs_hi	equ $-1
		ld hl, .rbptr
		inc (hl)
		ld c, (hl)

		ld hl, VARS_END
		ld de, $1111
.ptr		equ $-2
		ld a, $80
.token		equ $-1
		exa
		jr .do_unpack

; -----------------------------------------------------------------------------

.get_token	ld a, (de): inc de              ; 13    get new token from stream
		rla				; 4	cf=1!
		jr c, .match

.literal	exa				; 4
		ld a, (de): inc de              ; 13    get literal from stream
		dec l				; 4
		jp .next			; 10

.z_length	exa				; 4     get current token
		add a				; 4     get next flag
		jr z, .get_token		; 12/7

		jr nc, .literal			; 12/7

.match		exa				; 4
		ld a, (de): inc de		; 13    copy match_len
		inc a				; 4
		ld (hl), a			; 7
		dec l				; 4

		ld a, (de): inc de		; 13    copy match_pos
		ld (hl), a			; 7

.from_rb	add c				; 4
		ld c, a 			; 4
		ld a, (bc)			; 7     get byte from match

		ld c, $00			; 7     restore rbptr
.rbptr		equ $-1
.next		ld (bc), a			; 7     store byte

		dec l				; 4
		jr z, .leave			; 12/7

		exx
		ld b, l: out (c), e
		ld b, h: out (c), a
		inc e
		exx

		inc b				; 4

.do_unpack	ld a, (hl)			; 7     get match_len
		dec a				; 4
		jr z, .z_length			; 12/7  not in match

		ld (hl), a			; 7     still in match
		dec l				; 4     hl => match_pos
		ld a, (hl)			; 7     get match_pos
		jp .from_rb			; 10

.leave		ld (.ptr), de
		exa
		ld (.token), a
		exa

		or a
		ret m
		exx
		ld b, l: out (c), e
		ld b, h: out (c), a
		exx
		ret

PLAYER_SIZE	= $ - init

		display NANCY_RBUFS_ADDR, "..", NANCY_RBUFS_ADDR + RBUFS_SIZE - 1, ": ring buffers (", /d, RBUFS_SIZE, "b)"
		display VARS, "..", VARS + VARS_SIZE - 1, ": vars (", /d, VARS_SIZE, "b)"
		display init, "..", $-1, ": player (", /d, PLAYER_SIZE, "b)"
		display "total: ", /d, TOTAL_SIZE + PLAYER_SIZE, "b"

		endmodule
