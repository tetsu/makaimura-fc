; Stage 7: Astaroth's middle drawn as background (art: tools/convert-astaroth-bg.py).
;
; He is eight sprites wide, so anything level with him used to lose sprites. Each set in
; revg-astaroth-bg.inc holds background blocks for one pose, facing and X offset inside a
; 16 px attribute block, and the sprite pieces those blocks replace.
;
; - Two tile buffers. While one is shown, the next set streams into the other with the
;   sprite tiles' uploader (what Arthur and the shots leave of rs_budget).
; - When a set has arrived, one NMI rewrites the name table window (10 x 8 tiles) and the
;   attributes. Sprites and background change in the same frame: he is drawn at the
;   shown set's X and pose, a few frames behind the object. Hits use the object.
; - Without a shown set (he has just appeared) all his pieces are sprites, as before.

s7b_kind = 10                   ; ok_astaroth in stage 7
s7b_none = $ff

.include "revg-astaroth-bg.inc"

.segment "BANK7"
s7b_fid_lo: .byte <rf_54C8, <rf_54DA, <rf_54EC, <rf_54FE, <rf_5512
s7b_fid_hi: .byte >rf_54C8, >rf_54DA, >rf_54EC, >rf_54FE, >rf_5512
s7b_fid_set: .byte 0, 32, 0, 64, 0      ; pose * 32
s7b_throne_attr:                        ; $23E0-$23EF
    .byte $00, $00, $00, $81, $04, $00, $00, $00
    .byte $00, $00, $00, $58, $52, $00, $00, $00
s7b_quad: .byte $03, $0c, $30, $c0

; Start of a frame's draw, once rs_budget is known: show the set that has arrived, or
; give the throne back when he is gone. Either takes the whole NMI budget.
s7b_begin:
    lda campaign_stage
    cmp #7
    bne @pillars
    lda s7b_flip                ; the last one has not been sent yet
    bne @no_budget
    ldx s7b_seen
    sta s7b_seen                ; A = 0
    txa
    bne @present
    lda #s7b_none
    sta s7b_load
    cmp s7b_cur
    beq @ret
    ldx rs_budget
    cpx #rs_max_req
    bcc @ret
    sta s7b_cur
    bcs @flip
@present:
    lda s7b_load
    cmp #s7b_none
    beq @ret
    lda s7b_load_i
    cmp s7b_load_n
    bcc @ret
    lda rs_budget
    cmp #rs_max_req
    bcc @ret
    ldx #s7b_set_vars - 1
:
    lda s7b_load,x
    sta s7b_cur,x
    dex
    bpl :-
    lda #s7b_none
    sta s7b_load
    lda s7b_buf
    eor #s7b_buffer_tiles
    sta s7b_buf
@flip:
    jsr s7b_compose
    inc s7b_flip
@no_budget:
    lda #0
    sta rs_budget
@ret:
    rts
@pillars:                       ; Stage 4: each fire pillar takes one tile's time
    lda s7b_flip
    bpl @ret
    lda rs_budget
    sec
    sbc s4f_n
    bcc @no_budget
    sta rs_budget
    rts

; In place of rs_draw_or_last for an object.
s7b_draw_obj:
    ldx rs_obj_i
    lda campaign_stage
    cmp #4
    beq @stage4
    cmp #7
    bne @normal
    lda ob_kind,x
    cmp #s7b_kind
    bne @normal
    ldy #4
@find:
    lda s7b_fid_lo,y
    cmp rs_fid
    bne :+
    lda s7b_fid_hi,y
    cmp rs_fid+1
    beq @found
:
    dey
    bpl @find
@normal:
    jmp rs_draw_or_last
@stage4:
    lda ob_kind,x
    cmp #s4f_kind
    bne @normal
    ldy s4f_src,x
    beq @normal
    lda s4f_lvl,y
    beq @normal
    lda #0                      ; a fire pillar the background shows (revg-fire.inc)
    sta rs_missing
    rts
@found:
    inc s7b_seen
    lda rs_fid                  ; kept for the caller, which tracks the object's frame
    pha
    lda rs_fid+1
    pha
    lda rs_ox
    sec
    sbc #32
    sta s7b_x                   ; his left edge on the screen (the room does not scroll)
    eor #$ff
    clc
    adc #1
    and #15                     ; body X of the first whole 16 px block
    ora s7b_fid_set,y
    bit rs_mirror
    bvc :+
    ora #16
:
    cmp s7b_cur
    bne @want
    ldx s7b_x
    cpx s7b_cur_x
    beq @draw
@want:
    ldx s7b_load
    cpx #s7b_none
    bne @draw                   ; one at a time; the next starts from where he is then
    jsr s7b_start_load
@draw:
    lda s7b_cur
    cmp #s7b_none
    beq @all_sprites
    lda s7b_cur_fid
    sta rs_fid
    lda s7b_cur_fid+1
    sta rs_fid+1
    lda s7b_cur_mirror
    sta rs_mirror
    lda s7b_cur_x
    clc
    adc #32
    sta rs_ox
    lda #0
    adc #0
    sta rs_ox+1
    jsr rs_resolve
    lda rs_missing
    bne @emit
    lda rs_pal                  ; the red hit flash needs every piece
    bpl @emit
    ldx #0
    ldy #0
@byte:
    lda s7b_cur_drop,y
    sta rs_tmp
@bit:
    lsr rs_tmp
    bcc :+
    lda #$ff                    ; rs_emit skips pieces without a slot
    sta rs_piece_slot,x
:
    inx
    txa
    and #7
    bne @bit
    iny
    cpy #4
    bne @byte
@emit:
    jsr rs_emit_mapped
    jmp @restore
@all_sprites:
    jsr rs_draw_or_last
@restore:
    pla
    sta rs_fid+1
    pla
    sta rs_fid
    rts

; A = the set to stream next.
s7b_start_load:
    sta s7b_load
    lda s7b_x
    sta s7b_load_x
    lda rs_fid
    sta s7b_load_fid
    lda rs_fid+1
    sta s7b_load_fid+1
    lda rs_mirror
    sta s7b_load_mirror
    jsr s7b_map_load
    ldy #6
:
    lda (rs_lptr2),y
    sta s7b_load_head,y
    dey
    bpl :-
    lda s7b_load_head+2         ; blocks -> 32-byte uploads
    asl a
    sta s7b_load_n
    lda #0
    sta s7b_load_i
    rts

; The set being loaded at $8000 and rs_lptr2.
s7b_map_load:
    ldx s7b_load
    lda s7b_set_lo,x
    sta rs_lptr2
    lda s7b_set_hi,x
    sta rs_lptr2+1
    lda s7b_set_bank,x
    jmp select_bank0

; After the frame's sprite tiles: queue tiles of the next set in the uploads left over.
s7b_queue:
    lda s7b_load
    cmp #s7b_none
    beq @ret
    lda rs_up_n
    cmp rs_budget
    bcs @ret
    jsr s7b_map_load
@chunk:
    ldx rs_up_n
    cpx rs_budget
    bcs @ret
    lda s7b_load_i
    cmp s7b_load_n
    bcs @ret
    asl a                       ; tile = first + hidden buffer + chunk * 2
    adc #s7b_first_tile         ; C clear
    sta rs_tmp
    lda s7b_buf
    eor #s7b_buffer_tiles
    clc
    adc rs_tmp
    pha
    lsr a
    lsr a
    lsr a
    lsr a
    sta rs_up_hi,x
    pla
    asl a
    asl a
    asl a
    asl a
    sta rs_up_lo,x
    lda s7b_load_i              ; source = set + 7 + chunk * 32
    asl a
    asl a
    asl a
    asl a
    asl a
    php
    clc
    adc #7
    adc rs_lptr2
    sta rs_lptr
    lda rs_lptr2+1
    adc #0
    plp
    adc #0
    sta rs_lptr+1
    txa
    asl a
    asl a
    asl a
    asl a
    asl a
    tax
    ldy #0
:
    lda (rs_lptr),y
    sta rs_up_data,x
    inx
    iny
    cpy #32
    bne :-
    inc rs_up_n
    inc s7b_load_i
    bne @chunk
@ret:
    rts

; Build the name table window and attributes: the throne, with s7b_cur's blocks over it.
s7b_compose:
    lda s7b_cur_x
    lsr a
    lsr a
    lsr a
    lsr a
    cmp #11
    bcc :+
    lda #11                     ; keep the five blocks on the screen
:
    sta s7b_block
    asl a
    sta s7b_col
    ; The throne: 8 rows of 10 tiles.
    clc
    adc #<s7b_throne
    sta rs_lptr
    lda #>s7b_throne
    adc #0
    sta rs_lptr+1
    ldx #0
@row:
    ldy #0
:
    lda (rs_lptr),y
    sta s7b_nt,x
    inx
    iny
    cpy #10
    bne :-
    lda rs_lptr
    clc
    adc #32
    sta rs_lptr
    bcc :+
    inc rs_lptr+1
:
    cpx #80
    bne @row
    ldx #15
:
    lda s7b_throne_attr,x
    sta s7b_attr,x
    dex
    bpl :-
    lda s7b_cur
    cmp #s7b_none
    bne :+
    rts
:
    lda #s7b_first_tile
    clc
    adc s7b_buf
    sta rs_tmp                  ; tile
    lda s7b_cur_head
    sta s7b_bits
    lda s7b_cur_head+1
    sta s7b_bits+1
    lda #0
    sta rs_tmp+1                ; body row
@brow:
    lda s7b_cur_x
    clc
    adc #15
    ror a
    lsr a
    lsr a
    lsr a
    sta rs_tmp+2                ; screen block
    lda #4
    sta rs_tmp+3
@block:
    lsr s7b_bits+1
    ror s7b_bits
    bcc @next
    ldy rs_tmp+1
    lda rs_tmp+2
    sec
    sbc s7b_block
    asl a
    adc s7b_row_at,y
    tax
    lda rs_tmp
    sta s7b_nt,x
    adc #1                      ; C clear throughout
    sta s7b_nt+1,x
    adc #1
    sta s7b_nt+10,x
    adc #1
    sta s7b_nt+11,x
    adc #1
    sta rs_tmp
    tya                         ; attribute byte: (row / 2) * 8 + block / 2
    lsr a
    asl a
    asl a
    asl a
    sta s7b_x
    lda rs_tmp+2
    lsr a
    ora s7b_x
    tax
    tya                         ; its quarter: (row & 1) * 2 + (block & 1)
    and #1
    asl a
    sta s7b_x
    lda rs_tmp+2
    and #1
    ora s7b_x
    tay
    lda s7b_attr,x
    ora s7b_quad,y              ; palette 3
    sta s7b_attr,x
@next:
    inc rs_tmp+2
    dec rs_tmp+3
    bne @block
    inc rs_tmp+1
    lda rs_tmp+1
    cmp #4
    beq @ret
    jmp @brow
@ret:
    rts
s7b_row_at: .byte 0, 20, 40, 60

; NMI: send the window and the attributes (about 1,050 cycles; nothing else is queued).
s7b_upload:
    lda #0
    sta s7b_flip
    tax
    lda s7b_col
@row:
    ldy #$22
    sty $2006
    sta $2006
    .repeat 10, i
        ldy s7b_nt + i,x
        sty $2007
    .endrepeat
    clc
    adc #32
    tay
    txa
    adc #10                     ; C clear, or set after the last row
    tax
    tya
    cpx #80
    bcc @row
    lda #$23
    sta $2006
    lda #$e0
    sta $2006
    .repeat 16, i
        lda s7b_attr + i
        sta $2007
    .endrepeat
    rts
