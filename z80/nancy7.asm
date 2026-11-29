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
; Unpack and play frame
; -----------------------------------------------------------------------------
play		ld bc, $c0fd			; 10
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

.get_token	ld a, (de): inc de              ; 13	get new token from stream
		rla				; 4	cf <- type, sentinel 1 -> bit 0
		jr c, .match			; 12/7

.literal	exa				; 4
		ld a, (de): inc de              ; 13	get literal from stream
		dec l				; 4
		jp .next			; 10

.z_length	ld (hl), $01			; 10	reset match_len
		exa				; 4	get current token
		add a				; 4	get next flag
		jr z, .get_token		; 12/7
		jr nc, .literal			; 12/7

.match		ifdef NANCY_ENABLE_REP0
		add a				; 4	cf: 1 = distance follows, 0 = rep0
		jr z, .get_type			; 12/7	accumulator ran dry: next flag byte holds it
.type		jr nc, .rep			; 12/7
		endif

		exa				; 4	a = data byte, a' = accumulator
		ld a, (de): inc de		; 13	copy match_len
		ld (hl), a			; 7
		dec l				; 4

		ld a, (de): inc de		; 13	copy match_pos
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
		out (c), e: dec b		; 16	select register
		out (c), a: inc b		; 16	write to register
		inc e				; 4	next register
		exx				; 4	unpacker state back in
		inc b				; 4	next stream's ring page

.do_unpack	dec (hl)			; 7	get match_len
		jr z, .z_length			; 12/7	not in match

.get_mpos	dec l				; 4	hl => match_pos
		ld a, (hl)			; 7	get match_pos

.from_rb	add c				; 4
		ld c, a 			; 4
		ld a, (bc)			; 7	get byte from match
		ld c, $00			; 7	restore rbptr
.rbptr		equ $-1

.next		ld (bc), a			; 7	store byte
		dec l				; 4
		jp p, .out			; 10	$ff after the last stream

.leave		ld (.ptr), de			; 20	save stream pointer
		exa				; 4	a = flag accumulator
		ld (.token), a			; 13	save it for the next frame
		exa				; 4	a = last register byte

		or a				; 4
		ret z				; 11/5	ZF: skip envelope write
		exx				; 4
		out (c), e: dec b		; 16	select register
		out (c), a			; 12	write to register
		or a				; 4
		ret p				; 11/5	bit 7 set: EOF

		IFNDEF NANCY_ENABLE_LOOP
		ld a, $c9: ld (play), a
		ret
		ENDIF

; -----------------------------------------------------------------------------
; Init unpacker
; In: hl -> packed dump
; -----------------------------------------------------------------------------
		IFDEF NANCY_ENABLE_LOOP
loop		ld hl, 0
.ptr		equ $-2
		ld a, $80: ld (play.token), a
init		ld (play.ptr), hl
		ld (loop.ptr), hl
		ELSE
init		ld (play.ptr), hl
		ENDIF
		ld hl, VARS_END + 1
		dec l: ld (hl), $01: dec l: jr nz, $-3
		ret

PLAYER_SIZE	= $ - play

		display NANCY_RBUFS_ADDR, "..", NANCY_RBUFS_ADDR + RBUFS_SIZE - 1, ": ring buffers (", /d, RBUFS_SIZE, "b)"
		display VARS, "..", VARS + VARS_SIZE - 1, ": vars (", /d, VARS_SIZE, "b)"
		display play, "..", $-1, ": player (", /d, PLAYER_SIZE, "b)"
		display "total: ", /d, TOTAL_SIZE + PLAYER_SIZE, "b"

		endmodule
