		module nancy

STREAM_COUNT	= 14
RBUFS_SIZE	= STREAM_COUNT * 256
VARS_SIZE	= STREAM_COUNT * 2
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
		ld a, $80: ld (play.token), a
		ENDIF

		ld de, play.frames: ldi: ldi
		ld (play.ptr), hl
		ld bc, VARS_END + 1: ld a, $01
		dec c: ld (bc), a: dec c: jr nz, $-3

		IFNDEF NANCY_ENABLE_LOOP
		ret
		ENDIF

; -----------------------------------------------------------------------------
; Unpack and play frame
; Out: ZF is set if there are no more frames, reset otherwise
; -----------------------------------------------------------------------------
play		ld hl, 0			; 10	frames left
.frames		equ $-2
		ld a, l: or h			; 8
		IFDEF NANCY_ENABLE_LOOP
		jr z, restart			; 12/7
		ELSE
		ret z				; 11/5
		ENDIF
		dec hl				; 6
		ld (.frames), hl		; 16

		exx				; 4
		ld hl, $bfff			; 10
		ld c, $fd			; 7
		ld e, $00			; 7
		exx				; 4

		ld b, HIGH NANCY_RBUFS_ADDR	; 7	ring page of stream 0
.rbufs_hi	equ $-1
		ld hl, .rbptr			; 10	hl -> ring offset operand
		inc (hl)			; 11	advance shared ring offset
		ld c, (hl)			; 7	C = ring offset

		ld hl, VARS_END			; 10	walks down, 2 bytes per stream
		ld de, $1111			; 10	stream pointer, patched by .leave
.ptr		equ $-2
		ld a, $80			; 7	flag accumulator, patched by .leave
.token		equ $-1
		exa				; 4	data byte in a, accumulator in a'
		jr .do_unpack			; 12

; -----------------------------------------------------------------------------

.get_token	ld a, (de): inc de              ; 13    get new token from stream
		rla				; 4	cf <- type, sentinel 1 -> bit 0
		jr c, .match			; 12/7

.literal	exa				; 4
		ld a, (de): inc de              ; 13    get literal from stream
		dec l				; 4
		jp .next			; 10

.z_length	ld (hl), $01			; 10	reset match_len
		exa				; 4     get current token
		add a				; 4     get next flag
		jr z, .get_token		; 12/7
		jr nc, .literal			; 12/7

.match		ifdef NANCY_ENABLE_REP0
		add a				; 4	cf: 1 = distance follows, 0 = rep0
		jr z, .get_type			; 12/7	accumulator ran dry: next flag byte holds it
.type		jr nc, .rep			; 12/7
		endif

		exa				; 4	a = data byte, a' = accumulator
		ld a, (de): inc de		; 13    copy match_len
		ld (hl), a			; 7
		dec l				; 4

		ld a, (de): inc de		; 13    copy match_pos
		ld (hl), a			; 7
		jp .from_rb			; 10

		ifdef NANCY_ENABLE_REP0
.rep		exa				; 4
		ld a, (de): inc de		; 13	copy match_len
		ld (hl), a			; 7
		jp .get_mpos			; 1	reuse the previous match_pos

.get_type	ld a, (de): inc de		; 13	next flag byte
		rla				; 4	cf = type bit, sentinel 1 in bit0
		jr .type			; 12
		endif

.out		exx				; 4	AY ports in
		ld b, l: out (c), e		; 4+12	select register e'
		ld b, h: out (c), a		; 4+12	write a to the data port
		inc e				; 4	next register
		exx				; 4	unpacker state back in

		inc b				; 4	next stream's ring page

.do_unpack	dec (hl)			; 7     get match_len
		jr z, .z_length			; 12/7  not in match

.get_mpos	dec l				; 4     hl => match_pos
		ld a, (hl)			; 7     get match_pos

.from_rb	add c				; 4
		ld c, a 			; 4
		ld a, (bc)			; 7     get byte from match

		ld c, $00			; 7     restore rbptr
.rbptr		equ $-1
.next		ld (bc), a			; 7     store byte
		dec l				; 4
		jp p, .out			; 10	$ff after the last stream

.leave		ld (.ptr), de			; 20	save stream pointer
		exa				; 4	a = flag accumulator
		ld (.token), a			; 13	save it for the next frame
		exa				; 4	a = last register byte

		or a				; 4
		ret m				; 11/5	bit 7 set: skip envelope write
		exx				; 4
		ld b, l: out (c), e		; 16	select register
		ld b, h: out (c), a		; 16	write to register
		exx				; 4
		ret				; 10

PLAYER_SIZE	= $ - init

		display NANCY_RBUFS_ADDR, "..", NANCY_RBUFS_ADDR + RBUFS_SIZE - 1, ": ring buffers (", /d, RBUFS_SIZE, "b)"
		display VARS, "..", VARS + VARS_SIZE - 1, ": vars (", /d, VARS_SIZE, "b)"
		display init, "..", $-1, ": player (", /d, PLAYER_SIZE, "b)"
		display "total: ", /d, TOTAL_SIZE + PLAYER_SIZE, "b"

		endmodule
