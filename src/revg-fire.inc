; Stage 4: fire pillars drawn as background (tables: tools/convert-fire-bg.py, bank 52).
;
; They stand still on the 16 px grid, so a pillar is 2 x 8 name table cells and three
; attribute bytes. s4f_lvl says what the name table shows for each placed pillar:
; 0 = the stage (it is drawn as sprites), else level * 2 - 1 + mirror (level 1-3).
; - s4f_update (after the background stream) compares it with the objects and queues up to
;   two pillars for the NMI. Heights go first; on quiet frames one pillar is mirrored, in
;   turn, for the flicker. One pillar costs about as much as one sprite tile.
; - Columns streamed while scrolling get the flames from s4f_overlay.
; - Only from camera column s4f_first_camera, where palette 3 and the tiles are theirs.
; Hits, timing and the first pillar (off the grid) are unchanged.

s4f_kind = 8                    ; ok_fire in stages 3 and 4
s4f_buf_size = 22
.assert revg_bg_view_rows = 13, error, "revg-fire.inc expects 13 map rows"

.segment "BANK50"
s4f_reset:
    lda #0
    ldx #15
:
    sta s4f_lvl,x
    dex
    bpl :-
    ldx #ob_max - 1
:
    sta s4f_src,x
    dex
    bpl :-
    sta s7b_flip
    rts

s4f_update:
    lda revg_bg_active
    cmp #2
    bne @ret0
    lda s7b_flip                ; the last ones have not been sent yet
    beq :+
@ret0:
    rts
:
    sta s4f_n
    lda #revg4_bg_map_bank
    jsr select_bank2
    lda #0
    ldx #15
:
    sta s4f_want,x
    dex
    bpl :-
    ; What each pillar object wants.
    ldx #ob_max - 1
@object:
    lda #0
    sta s4f_src,x
    lda ob_kind,x
    cmp #s4f_kind
    bne @next_object
    lda ob_xl,x
    and #15
    cmp #8
    bne @next_object
    lda ob_xh,x
    asl a
    asl a
    asl a
    asl a
    sta s4f_tmp
    lda ob_xl,x
    lsr a
    lsr a
    lsr a
    lsr a
    ora s4f_tmp
    ldy #15
:
    cmp s4f_block,y
    beq @found
    dey
    bne :-
    beq @next_object
@found:
    tya
    sta s4f_src,x
    lda revg_cam_col
    cmp #s4f_first_camera
    bcc @next_object
    lda ob_yl,x                 ; Y 32, 40, 48 -> level 1, 2, 3
    sec
    sbc #24
    lsr a
    lsr a
    lsr a
    cmp #4
    bcs @next_object
    sta s4f_want,y
@next_object:
    dex
    bpl @object

    ; Pillars this NMI can take, as for sprite tiles (revg_draw_sprites).
    ldx #0
    lda pan_need_col
    bpl @limit
    lda campaign_hud_dirty
    ora revg_fade_pending
    ora revg_pal_pending
    beq :+
    inx
:
    lda revg_chr_count
    beq @clean                  ; 2, or 1 with a HUD or palette update
    cmp #2
    bcs @none
    cpx #1                      ; with one background tile: 1, or 0
    beq @none
    ldx #1
    bne @limit
@none:
    ldx #0
    beq @limit
@clean:
    cpx #1
    beq @limit
    ldx #2
@limit:
    stx s4f_room

    ldy #15
@pillar:
    lda s4f_block,y
    beq @next
    sec
    sbc revg_cam_col
    cmp #17
    bcc @on_screen
    beq @next                   ; just outside: its columns may still come in
    cmp #$ff
    beq @next
    lda #0                      ; far away: the stream redraws its columns before it shows
    sta s4f_lvl,y
    beq @next
@on_screen:
    lda s4f_lvl,y
    clc
    adc #1
    lsr a
    cmp s4f_want,y
    beq @next
    ldx s4f_room
    beq @next
    cmp #0
    bne :+
    ldx revg_q_head             ; from sprites: once all tiles are in
    cpx revg_q_tail
    bne @next
:
    lda s4f_want,y
    beq :+
    asl a
    sbc #0                      ; C clear: level * 2 - 1
:
    jsr s4f_emit
    dec s4f_room
@next:
    dey
    bne @pillar

    lda s4f_room                ; nothing to resize: mirror one
    cmp #2
    bne @done
    ldx #15
    ldy s4f_turn
@turn:
    dey
    bne :+
    ldy #15
:
    lda s4f_lvl,y
    beq :+
    lda s4f_block,y
    sec
    sbc revg_cam_col
    cmp #17
    bcc @mirror
:
    dex
    bne @turn
    beq @done
@mirror:
    sty s4f_turn
    ldx s4f_lvl,y
    dex
    txa
    eor #1
    tax
    inx
    txa
    jsr s4f_emit
@done:
    lda s4f_n
    beq @ret
    lda #$80
    sta s7b_flip
@ret:
    rts

; Show A (as in s4f_lvl) for pillar Y: fill the next buffer. Keeps Y.
s4f_emit:
    sta s4f_lvl,y
    sty s4f_y
    tax
    beq :+
    jsr s4f_cell_ptr
:
    lda s4f_y                   ; revg_ptr = the stage's cells
    asl a
    asl a
    asl a
    asl a
    clc
    adc #<s4f_under
    sta revg_ptr
    lda #>s4f_under
    adc #0
    sta revg_ptr+1
    ldx #0
    lda s4f_n
    beq :+
    ldx #s4f_buf_size
:
    lda s4f_block,y
    and #$10
    lsr a
    lsr a
    ora #$22
    sta s4f_buf,x
    lda s4f_block,y
    and #15
    asl a
    ora #$c0                    ; row 22
    sta s4f_buf+1,x
    lda s4f_block,y
    and #15
    lsr a
    ora #$e8                    ; attribute row 5
    sta s4f_buf+18,x
    ; Attributes: the stage's, this pillar's and its neighbour's in the same bytes.
    lda s4f_attr5,y
    sta s4f_attr
    lda s4f_attr6,y
    sta s4f_attr+1
    lda s4f_attr7,y
    sta s4f_attr+2
    txa
    pha
    jsr s4f_or_palette
    lda s4f_mate,y
    beq :+
    tay
    jsr s4f_or_palette
:
    pla
    tax
    lda s4f_attr
    sta s4f_buf+19,x
    lda s4f_attr+1
    sta s4f_buf+20,x
    lda s4f_attr+2
    sta s4f_buf+21,x
    ldy s4f_y
    lda s4f_lvl,y
    beq @stage
    ldy #0
@cell:
    lda (revg_ptr2),y
    bne :+
    lda (revg_ptr),y
:
    sta s4f_buf+2,x
    inx
    iny
    cpy #16
    bne @cell
    beq @out
@stage:
    ldy #0
:
    lda (revg_ptr),y
    sta s4f_buf+2,x
    inx
    iny
    cpy #16
    bne :-
@out:
    inc s4f_n
    ldy s4f_y
    rts

; revg_ptr2 = the 16 cells of X (an s4f_lvl value, not 0).
s4f_cell_ptr:
    dex
    txa
    asl a
    asl a
    asl a
    asl a
    clc
    adc #<s4f_cells
    sta revg_ptr2
    lda #>s4f_cells
    adc #0
    sta revg_ptr2+1
    rts

; Give pillar Y's blocks palette 3 in s4f_attr (rows 20-23, 24-27, 28-31). Keeps Y.
s4f_or_palette:
    lda s4f_lvl,y
    clc
    adc #1
    and #$0e                    ; level * 2
    sta s4f_tmp
    lda s4f_block,y
    lsr a
    lda s4f_tmp
    adc #0                      ; + 1 in the right half of the byte
    tax
    lda s4f_attr
    ora s4f_mask5,x
    sta s4f_attr
    lda s4f_attr+1
    ora s4f_mask6,x
    sta s4f_attr+1
    lda s4f_attr+2
    ora s4f_mask7,x
    sta s4f_attr+2
    rts
s4f_mask5: .byte $00, $00, $00, $00, $00, $00, $30, $c0
s4f_mask6: .byte $00, $00, $30, $c0, $33, $cc, $33, $cc
s4f_mask7: .byte $00, $00, $03, $0c, $03, $0c, $03, $0c

; The Stage 4 column just prepared (bank 52 selected): add the pillars shown in it.
s4f_overlay:
    lda revg_col_attr+4
    sta s4f_attr
    lda revg_col_attr+5
    sta s4f_attr+1
    lda revg_col_attr+6
    sta s4f_attr+2
    ldy #15
@pillar:
    lda s4f_lvl,y
    beq @next
    lda s4f_block,y
    eor revg_mcol
    cmp #2
    bcs @next                   ; not in these attribute bytes
    tax
    bne @palette                ; the block beside it
    ldx s4f_lvl,y
    jsr s4f_cell_ptr
    sty s4f_y
    ldy #0
    lda pan_data_x
    lsr a
    bcc :+
    ldy #8
:
    ldx #0
:
    lda (revg_ptr2),y
    beq :+
    sta pan_col_tiles+18,x
:
    iny
    inx
    cpx #8
    bne :--
    ldy s4f_y
@palette:
    jsr s4f_or_palette
@next:
    dey
    bne @pillar
    lda s4f_attr
    sta revg_col_attr+4
    lda s4f_attr+1
    sta revg_col_attr+5
    lda s4f_attr+2
    sta revg_col_attr+6
    rts

; NMI (from revg_spr_upload_b7): about 260 cycles a pillar.
.macro s4f_send at
    lda pan_ctrl
    ora #4                      ; down the columns
    sta $2000
    ldx at
    stx $2006
    ldy at + 1
    sty $2006
    .repeat 8, i
        lda at + 2 + i
        sta $2007
    .endrepeat
    iny
    stx $2006
    sty $2006
    .repeat 8, i
        lda at + 10 + i
        sta $2007
    .endrepeat
    inx                         ; $23 or $27
    lda at + 18
    .repeat 3, i
        stx $2006
        sta $2006
        ldy at + 19 + i
        sty $2007
        .if i < 2
            adc #8              ; C clear
        .endif
    .endrepeat
.endmacro
s4f_upload:
    clc
    s4f_send s4f_buf
    dec s4f_n
    bne :+
    jmp @sent
:
    s4f_send s4f_buf + s4f_buf_size
@sent:
    lda #0
    sta s4f_n
    sta s7b_flip
    lda pan_ctrl
    sta $2000
    rts
