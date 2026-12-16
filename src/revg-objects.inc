; Stage 1 sprites from the arcade frames (REVG_STAGE1): Arthur, his shots, the enemies,
; items and effects are drawn with the Revision G animation frames that
; tools/convert-revg-sprites.py converts (revg-sprite-data.inc, docs/revision-g-sprites.md).
;
; - A frame is a list of 8x16 pieces placed around the object point as the arcade
;   places its 16x16 sprites. rf_XXXX is the frame at arcade address $XXXX.
; - The 732 tiles do not fit the 128 sprite slots of CHR-RAM, so the slots are a cache:
;   a piece whose tile is not resident takes the slot used longest ago (not in the last
;   two frames), and the NMI uploads up to rs_max_req tiles a frame. A frame whose tiles
;   cannot all be loaded this frame is drawn as the object's previous frame instead.
; - Animations step as the arcade's $8ED7 does: a frame shows for its duration + 1
;   frames, then the next one.

rs_slots = 128
rs_max_req = 4
rs_max_pieces = 32

.segment "ZEROPAGE"
rs_ptr: .res 2
rs_lptr: .res 2
rs_lptr2: .res 2
rs_clock: .res 1
rs_frame: .res 1
rs_budget: .res 1
rs_req_n: .res 1
rs_fid: .res 2
rs_ox: .res 2
rs_oy: .res 2
rs_mirror: .res 1               ; 0, or $40 to mirror the frame around the object X
rs_pal: .res 1                  ; $ff: the frame's palettes; 0-3: one palette for all
rs_oam: .res 1
rs_full: .res 1
rs_count: .res 1
rs_missing: .res 1
rs_tid: .res 2
rs_scan: .res 1
rs_save_y: .res 1
rs_pi: .res 1
rs_py: .res 1
rs_pyl: .res 1
rs_px: .res 1
rs_ptile: .res 1
rs_tmp: .res 4
rs_nmi_half: .res 1
rs_shot_i: .res 1
rs_y_max_page: .res 1
rs_obj_i: .res 1
rs_obj_n: .res 1
rs_a_cur: .res 2
rs_a_next: .res 2
rs_a_cnt: .res 1
rs_last: .res 2                 ; the fallback frame of the object being drawn
rs_stage_bank: .res 1

.segment "WRAM"
rs_tile_slot:
rs_tile_slot_0: .res 256        ; tile id 0..1023 -> slot + 1, 0 when not resident
rs_tile_slot_1: .res 256
rs_tile_slot_2: .res 256
rs_tile_slot_3: .res 256
rs_slot_lo: .res rs_slots       ; the tile in each slot ($ff in rs_slot_hi: free)
rs_slot_hi: .res rs_slots
rs_slot_stamp: .res rs_slots    ; rs_frame when the slot was last drawn
rs_req_pad_old: .res 9          ; Preserves WRAM layout for symbols before fe_map_pin_late
rs_up_n: .res 1                 ; read by the NMI
rs_up_pad_old: .res 122         ; Expanded rs_req_*/rs_up_*/rs_piece_slot live after fe_map_pin_late
; Arthur
rp_kind: .res 1
rp_cur: .res 2
rp_next: .res 2
rp_cnt: .res 1
rp_prev_x: .res 2
rp_prev_feet: .res 1
rp_prev_lock: .res 1
rp_prev_armor: .res 1           ; Cached ap_armor so armor transitions immediately reload anim
rp_flip_timer: .res 1

; --- Objects (enemies, enemy shots, items, effects), updated in Bank 6 -----------------
ob_max = 20
ob_kind: .res ob_max            ; 0 = free (kinds in revg-enemies.inc)
ob_state: .res ob_max
ob_step: .res ob_max
ob_t0: .res ob_max
ob_t1: .res ob_max
ob_t2: .res ob_max
ob_xf: .res ob_max              ; X, 16.8 (arcade X)
ob_xl: .res ob_max
ob_xh: .res ob_max
ob_yf: .res ob_max              ; Y, 16.8 (arcade Y: up is positive)
ob_yl: .res ob_max
ob_yh: .res ob_max
ob_vxf: .res ob_max             ; speeds, 8.8 signed
ob_vxi: .res ob_max
ob_vyf: .res ob_max
ob_vyi: .res ob_max
ob_cur_l: .res ob_max           ; the frame on screen and the animation
ob_cur_h: .res ob_max
ob_nxt_l: .res ob_max
ob_nxt_h: .res ob_max
ob_cnt: .res ob_max
ob_mirror: .res ob_max
ob_flash: .res ob_max           ; frames left of a hit flash
ob_hp: .res ob_max
ob_var: .res ob_max
ob_flags: .res ob_max           ; ofl_* bits
ob_dir: .res ob_max             ; 0 right, 1 left
ob_by_l: .res ob_max            ; base Y (swing centre) or other per-kind values
ob_by_h: .res ob_max
ob_aux: .res ob_max
ob_aux2: .res ob_max
ob_carry: .res ob_max           ; non-zero: carries a pot (an item when it dies)
ob_src: .res ob_max             ; the placed enemy it came from, or $ff

.segment "CODE"
; NMI: upload the sprite tiles that the last draw requested (up to rs_max_req).
; Called from revg_upload with the PPU in +1 mode.
revg_spr_upload:
    lda rs_up_n
    ora s7b_flip
    beq @ret
    lda prg_bank2
    pha
    lda #7
    jsr select_bank2
    jsr revg_spr_upload_b7
    pla
    jmp select_bank2
@ret:
    rts

call_bank6_clear_seq:
    lda #7
    jsr select_bank2
    jsr revg_step_clear_seq
    bcs @clear_done
    jsr ap_follow_camera
    jmp submit_frame
@clear_done:
    jmp show_course_clear

.segment "BANK3"
; Forget every sprite tile (the slots' contents are not known any more) and Arthur's
; animation. Called with the stage visuals.
rs_init:
    lda #<rs_tile_slot
    sta rs_lptr
    lda #>rs_tile_slot
    sta rs_lptr+1
    ldx #4
    lda #0
    tay
:
    sta (rs_lptr),y
    iny
    bne :-
    inc rs_lptr+1
    dex
    bne :-
:
    sta rs_tile_slot_4,y
    iny
    bne :-
    ldx #rs_slots - 1
    lda #$ff
:
    sta rs_slot_hi,x
    dex
    bpl :-
    lda #0
    sta rs_up_n
    sta s7b_flip
    sta rs_req_n
    sta rs_clock
    sta rs_obj_phase
    ldx #ob_max - 1
:
    sta ob_last_kind,x
    dex
    bpl :-
    lda #$ff
    sta s7b_cur
    sta s7b_load
    sta rp_kind
    sta rp_prev_armor
    lda #<rf_9596
    sta rp_cur
    sta rp_last
    lda #>rf_9596
    sta rp_cur+1
    sta rp_last+1
    rts

revg_spr_palettes:
    revg_spr_palette_bytes

.segment "BANK7"
.assert rs_max_req = 4, error, "revg_spr_upload_b7 expects rs_max_req = 4"
.macro rs_upload_one_tile idx
    lda rs_up_hi + idx
    sta $2006
    lda rs_up_lo + idx
    sta $2006
    .repeat 32, i
        lda rs_up_data + (idx * 32) + i
        sta $2007
    .endrepeat
.endmacro

; Fast unrolled NMI sprite tile uploader (~278 cycles/tile, zero indexing overhead).
revg_spr_upload_b7:
    lda s7b_flip
    beq @tiles
    bmi @pillars
    jsr s7b_upload
    jmp @tiles
@pillars:
    lda prg_bank1
    pha
    lda #50
    jsr select_bank1
    jsr s4f_upload
    pla
    jsr select_bank1
@tiles:
    lda rs_up_n
    bne :+
    rts
:
    rs_upload_one_tile 0
    dec rs_up_n
    bne :+
    rts
:
    rs_upload_one_tile 1
    dec rs_up_n
    bne :+
    rts
:
    rs_upload_one_tile 2
    dec rs_up_n
    bne :+
    rts
:
    rs_upload_one_tile 3
    lda #0
    sta rs_up_n
    rts

; rs_fid -> its record bank at $8000 and rs_ptr.
rs_map_fid:
    lda rs_fid+1
    lsr a
    lsr a
    lsr a
    lsr a
    lsr a
    clc
    adc #revg_spr_meta_bank
    cmp prg_bank0
    beq :+
    jsr select_bank0
:
    lda rs_fid
    sta rs_ptr
    lda rs_fid+1
    and #$1f
    ora #$80
    sta rs_ptr+1
    rts

; Step the animation in rs_a_*: a frame shows for its duration + 1 frames.
rs_anim_step:
    lda rs_a_cnt
    beq @advance
    dec rs_a_cnt
    rts
@advance:
    lda rs_a_next
    sta rs_a_cur
    sta rs_fid
    lda rs_a_next+1
    sta rs_a_cur+1
    sta rs_fid+1
    jsr rs_map_fid
    ldy #0
    lda (rs_ptr),y
    sta rs_a_cnt
    iny
    lda (rs_ptr),y
    sta rs_a_next
    iny
    lda (rs_ptr),y
    sta rs_a_next+1
    rts

; Cache miss path: allocate/evict a slot for rs_tid (with Y = rs_tid low) if budget allows.
; Returns A = slot with C clear, or C set on failure.
rs_get_slot_miss:
    lda rs_req_n
    cmp rs_budget
    bcs @fail
    jsr rs_evict
    bcs @fail
    txa
    clc
    adc #1
    ldy rs_tid+1
    beq @set0
    cpy #1
    beq @set1
    cpy #2
    beq @set2
    cpy #3
    beq @set3
    ldy rs_tid
    sta rs_tile_slot_4,y
    jmp @queued
@set3:
    ldy rs_tid
    sta rs_tile_slot_3,y
    jmp @queued
@set0:
    ldy rs_tid
    sta rs_tile_slot_0,y
    jmp @queued
@set1:
    ldy rs_tid
    sta rs_tile_slot_1,y
    jmp @queued
@set2:
    ldy rs_tid
    sta rs_tile_slot_2,y
@queued:
    lda rs_tid
    sta rs_slot_lo,x
    lda rs_tid+1
    sta rs_slot_hi,x
    lda rs_frame
    sta rs_slot_stamp,x
    ldy rs_req_n
    txa
    sta rs_req_slot,y
    lda rs_tid
    sta rs_req_lo,y
    lda rs_tid+1
    sta rs_req_hi,y
    inc rs_req_n
    txa
    clc
    rts
@fail:
    sec
    rts

; X = a free slot, or the next one (clock order) not drawn in the last two frames; its
; old tile is forgotten. C set when every slot is in use.
rs_evict:
    lda #rs_slots
    sta rs_scan
@scan:
    ldx rs_clock
    inx
    txa
    and #rs_slots - 1
    sta rs_clock
    tax
    ; In Stage 7, pin slots 0..77 (all 6 pre-loaded Astaroth frames) so Astaroth never re-streams.
    lda campaign_stage
    cmp #7
    bne :+
    cpx #78
    bcc @scan_next
:
    lda rs_slot_hi,x
    bmi @take
    lda rs_frame
    sec
    sbc rs_slot_stamp,x
    cmp #2
    bcs @drop
@scan_next:
    dec rs_scan
    bne @scan
    sec
    rts
@drop:
    ldy rs_slot_lo,x
    lda rs_slot_hi,x
    beq @clr0
    cmp #1
    beq @clr1
    cmp #2
    beq @clr2
    cmp #3
    beq @clr3
    lda #0
    sta rs_tile_slot_4,y
    clc
    rts
@clr3:
    lda #0
    sta rs_tile_slot_3,y
    clc
    rts
@clr0:
    lda #0
    sta rs_tile_slot_0,y
    clc
    rts
@clr1:
    lda #0
    sta rs_tile_slot_1,y
    clc
    rts
@clr2:
    lda #0
    sta rs_tile_slot_2,y
@take:
    clc
    rts

; Find (or load) the slot of every piece of rs_fid; rs_missing counts the pieces that
; could not get one. Fast-paths resident tiles directly through rs_tile_slot_0..3.
rs_resolve:
    jsr rs_map_fid
    lda #0
    sta rs_missing
    ldy #3
    lda (rs_ptr),y
    cmp #rs_max_pieces + 1
    bcc :+
    lda #rs_max_pieces
:
    sta rs_count
    tax
    beq @done
    ldx #0
    ldy #6
@piece:
    lda (rs_ptr),y
    sta rs_tid
    iny
    sty rs_py
    lda (rs_ptr),y
    and #$1c
    beq @p0
    cmp #$04
    beq @p1
    cmp #$08
    beq @p2
    cmp #$0c
    beq @p3
    ldy rs_tid
    lda rs_tile_slot_4,y
    bne @hit
    lda #4
    bne @miss
@p3:
    ldy rs_tid
    lda rs_tile_slot_3,y
    bne @hit
    lda #3
    bne @miss
@p0:
    ldy rs_tid
    lda rs_tile_slot_0,y
    bne @hit
    beq @miss_a
@p1:
    ldy rs_tid
    lda rs_tile_slot_1,y
    bne @hit
    lda #1
    bne @miss
@p2:
    ldy rs_tid
    lda rs_tile_slot_2,y
    beq @miss2
@hit:
    tay
    dey
    lda rs_frame
    sta rs_slot_stamp,y
    tya
    sta rs_piece_slot,x
@advance:
    lda rs_py
    clc
    adc #3
    tay
    inx
    cpx rs_count
    bne @piece
@done:
    rts
@miss2:
    lda #2
@miss:
@miss_a:
    sta rs_tid+1
    stx rs_pi
    jsr rs_get_slot_miss
    ldx rs_pi
    bcc :+
    inc rs_missing
    lda #$ff
:
    sta rs_piece_slot,x
    jmp @advance

; Write the pieces of rs_fid (after rs_resolve) to OAM around rs_ox, rs_oy (the OAM Y
; of the object point's row: 255 - Y + camera).
rs_emit:
    jsr rs_map_fid
rs_emit_mapped:
    lda rs_full
    bne @ret
    lda rs_count
    bne @emit_go
@ret:
    rts
@emit_go:
    ; Alternate piece emit order every frame so wide bosses (>8 sprites/scanline with
    ; Arthur or shots) flicker across both sides instead of permanently losing one half.
    lda rs_frame
    and #1
    bne @emit_rev_init
    ldx #0
    ldy #4
    bne @piece
@emit_rev_init:
    ldx rs_count
    txa
    asl a
    asl a
    tay
    dex
@piece:
    stx rs_pi
    sty rs_py
    lda rs_piece_slot,x
    cmp #$ff
    bne :+
    jmp @next
:
    asl a
    ora #1
    sta rs_ptile
    lda (rs_ptr),y              ; top
    ldx #0
    cmp #$80
    bcc :+
    dex
:
    clc
    adc rs_oy
    sta rs_pyl
    txa
    adc rs_oy+1
    bne @next
    lda rs_pyl
    cmp #239
    bcs @next
    cmp #hud_rows * 8 - 1
    bcc @next
    iny
    lda (rs_ptr),y              ; left
    bit rs_mirror
    bvc :+
    eor #$ff
    sec
    sbc #7
:
    ldx #0
    cmp #$80
    bcc :+
    dex
:
    clc
    adc rs_ox
    sta rs_px
    txa
    adc rs_ox+1
    bne @next
    iny
    iny
    lda (rs_ptr),y              ; attribute
    and #$c3
    eor rs_mirror
    ldx rs_pal
    bmi :+
    and #$fc
    ora rs_pal
:
    ldy rs_pyl
    ldx rs_no_bg_prio
    bne @prio_ok
    ldx pan_y_page
    cpx stage_cam_y_max_page
    bne @prio_ok
    cpy #208                    ; arcade BG attr bit 3: rows 13-14 (grass/water foreground)
    bcc @prio_ok
    ora #$20                    ; OAM behind-BG priority for underground/underwater pieces
@prio_ok:
    ldx rs_oam
    sta sprites+2,x
    tya
    sta sprites,x
    lda rs_ptile
    sta sprites+1,x
    lda rs_px
    sta sprites+3,x
    txa
    clc
    adc #4
    sta rs_oam
    bne @next
    lda #1
    sta rs_full
    rts
@next:
    ldx rs_pi
    lda rs_frame
    and #1
    bne @next_rev
    lda rs_py
    clc
    adc #4
    tay
    inx
    cpx rs_count
    beq @done
    jmp @piece
@next_rev:
    dex
    bmi @done
    lda rs_py
    sec
    sbc #4
    tay
    jmp @piece
@done:
    rts

; Draw rs_fid, or rs_last when rs_fid's tiles cannot all be loaded this frame. Returns
; the frame drawn in rs_fid.
rs_draw_or_last:
    jsr rs_resolve
    lda rs_missing
    beq @emit_now
    lda rs_last
    ora rs_last+1
    beq @emit_now
    lda rs_last
    cmp rs_fid
    bne @try_last
    lda rs_last+1
    cmp rs_fid+1
    bne @try_last
@emit_now:
    jmp rs_emit_mapped
@try_last:
    lda rs_fid
    pha
    lda rs_fid+1
    pha
    lda rs_last
    sta rs_fid
    lda rs_last+1
    sta rs_fid+1
    jsr rs_resolve
    lda rs_missing
    bne @partial
    pla
    pla
    jmp rs_emit_mapped
@partial:
    pla
    sta rs_fid+1
    pla
    sta rs_fid
    jsr rs_resolve
    jmp rs_emit_mapped

; A = world X low, X = high -> rs_ox (minus the camera).
rs_set_x:
    sec
    sbc camera_low
    sta rs_ox
    txa
    sbc camera_high
    sta rs_ox+1
    rts

; A = FC world Y low (254 - arcade Y), X = high -> rs_oy = Y + 1 - camera.
rs_set_fc_y:
    sec
    adc #0
    bcc :+
    inx
:
    sec
    sbc ap_cam_y_lo
    sta rs_oy
    txa
    sbc ap_cam_y_hi
    sta rs_oy+1
    rts

; A = arcade Y low, X = high -> rs_oy = Y_top - Y - camera.
; Y_top: $00FF (1p), $01FF (2p), $03BF (4p Stage 3), $04AF (5p Stage 5 & 6).
rs_set_arcade_y:
    sta rs_tmp
    stx rs_tmp+1
    lda #$ff
    ldy rs_y_max_page
    cpy #3
    bne :+
    lda #$bf
    bne @ytop_ok
:
    cpy #4
    bne @ytop_ok
    lda #$af
@ytop_ok:
    sec
    sbc rs_tmp
    sta rs_tmp
    lda rs_y_max_page
    sbc rs_tmp+1
    tax
    lda rs_tmp
    sec
    sbc ap_cam_y_lo
    sta rs_oy
    txa
    sbc ap_cam_y_hi
    sta rs_oy+1
    rts

; --- The frame ---------------------------------------------------------------------
revg_draw_sprites:
    lda prg_bank0
    sta rs_stage_bank
    lda stage_cam_y_max_page
    sta rs_y_max_page
    jsr rs_drop_unsent
    inc rs_frame
    lda #0
    sta rs_oam
    sta rs_full
    sta rs_req_n
    sta rs_no_bg_prio
    ; Cap sprite CHR uploads to stay within NTSC VBlank (2273 cycles) alongside
    ; BG scroll nametable, BG CHR streaming, HUD updates, palette fades, and OAM DMA.
    ; Unrolled revg_spr_upload_b7 takes ~278 cyc/tile, fitting 4 tiles on clean frames.
    lda demo_active
    beq @normal_budget
    ldx #2
    lda campaign_hud_dirty
    ora revg_fade_pending
    bne @set_budget             ; 2 sprite tiles when HUD or palette fade uploads in opening.
    ldx #4
    bne @set_budget
@normal_budget:
    ldx #0
    lda pan_need_col
    bpl @set_budget             ; Defer sprite CHR on any BG column upload frame.
    lda pan_need_row
    bpl @set_budget             ; Defer sprite CHR on any BG row upload frame.
    lda revg_chr_count
    cmp #2
    bcs @set_budget             ; Defer sprite CHR when 2+ BG CHR tiles upload.
    cmp #1
    bne @no_bg_chr
    ldx #1
    lda campaign_hud_dirty
    ora revg_fade_pending
    ora revg_pal_pending
    ora gate_open_pending
    bne @set_budget             ; 1 sprite tile when 1 BG CHR tile + HUD/fade/pal/gate upload.
    ldx #2                      ; 2 sprite tiles when only 1 BG CHR tile uploads.
    bne @set_budget
@no_bg_chr:
    ldx #2
    lda campaign_hud_dirty
    ora revg_fade_pending
    bne @set_budget             ; 2 sprite tiles when HUD or palette fade uploads.
    ldx #4                      ; 4 sprite tiles on clean non-scroll frames (boss fights).
@set_budget:
    stx rs_budget
    jsr s7b_begin
    lda demo_active
    beq :+
    jsr rs_draw_opening
    jmp @hide
:
    ; OAM scanline priority: Arthur (1st, never flickers) -> Platforms -> Enemies -> Weapons.
    ; Mode 0 (OFF): weapons last on 3 of 4 frames, ahead of enemies on 1 of 4 frames.
    ; Mode 1 (SMART): fair +7/-7 alternating OAM shuffle + 1:1 enemy/weapon alternation (zero forced drops).
    ; Mode 2 (CAP 3): max 3 enemies / 3 enemy shots / 3 weapons per frame, with fair +7/-7 rotation.
    lda #0
    sta rs_cap_enemy
    sta rs_cap_eshot
    sta rs_cap_wep
    lda opt_sprite_mode
    beq @mode_prep_done
    inc rs_wep_phase
    lda rs_wep_phase
    cmp #ap_max_shots
    bcc :+
    lda #0
    sta rs_wep_phase
:
@mode_prep_done:
    jsr rp_draw_player
    lda opt_sprite_mode
    beq @order_normal
    lda rs_frame
    and #1
    beq @alt_shots_first
    jsr rs_draw_platforms
    jsr rs_draw_objects
    jsr rs_draw_shots
    jmp @hide
@alt_shots_first:
    jsr rs_draw_shots
    jsr rs_draw_objects
    jsr rs_draw_platforms
    jmp @hide
@order_normal:
    jsr rs_draw_platforms
    lda rs_frame
    and #3
    beq @shots_first
@objs_first:
    jsr rs_draw_objects
    jsr rs_draw_shots
    jmp @hide
@shots_first:
    jsr rs_draw_shots
    jsr rs_draw_objects
@hide:
    ; Hide the rest.
    lda rs_full
    bne @flush
    ldx rs_oam
    lda #$f8
:
    sta sprites,x
    inx
    inx
    inx
    inx
    bne :-
@flush:
    jsr rs_flush
    lda rs_stage_bank
    jmp select_bank0

; Tiles the last draw requested that no NMI has sent (the draw ran twice without one, as
; while a stage loads) are not in their slots: forget them, so this draw loads them
; again instead of drawing what the slots held before.
rs_drop_unsent:
    ldx rs_up_n
    beq @done
@tile:
    dex
    lda rs_up_hi,x
    cmp #>chr_sprite_address
    bcs :+
    lda #0                      ; background tiles of Astaroth: send the set again
    sta s7b_load_i
    beq @next
:
    lda rs_up_hi,x              ; the slot: (address - chr_sprite_address) / 32
    and #$0f
    asl a
    asl a
    asl a
    sta rs_tmp
    lda rs_up_lo,x
    lsr a
    lsr a
    lsr a
    lsr a
    lsr a
    ora rs_tmp
    tay
    lda rs_slot_hi,y
    bmi @next
    cmp #4
    beq @slot4
    clc
    adc #>rs_tile_slot
    sta rs_lptr2+1
    lda #<rs_tile_slot
    sta rs_lptr2
    jmp @clear_slot
@slot4:
    lda #<rs_tile_slot_4
    sta rs_lptr2
    lda #>rs_tile_slot_4
    sta rs_lptr2+1
@clear_slot:
    lda rs_slot_lo,y
    pha
    lda #$ff
    sta rs_slot_hi,y
    pla
    tay
    lda #0
    sta (rs_lptr2),y
@next:
    txa
    bne @tile
    stx rs_up_n
@done:
    rts

; Copy the requested tiles for the NMI.
rs_flush:
    ldx #0
    stx rs_tmp
@tile:
    cpx rs_req_n
    beq @done
    stx rs_tmp+1
    lda rs_req_hi,x
    clc
    adc #revg_spr_tile_bank
    jsr select_bank0
    ldx rs_tmp+1
    lda rs_req_lo,x
    pha
    lsr a
    lsr a
    lsr a
    ora #$80
    sta rs_lptr2+1
    pla
    asl a
    asl a
    asl a
    asl a
    asl a
    sta rs_lptr2
    lda rs_req_slot,x
    pha
    lsr a
    lsr a
    lsr a
    ora #>chr_sprite_address
    sta rs_up_hi,x
    pla
    asl a
    asl a
    asl a
    asl a
    asl a
    sta rs_up_lo,x
    ldx rs_tmp
    ldy #0
:
    lda (rs_lptr2),y
    sta rs_up_data,x
    inx
    iny
    cpy #32
    bne :-
    stx rs_tmp
    ldx rs_tmp+1
    inx
    jmp @tile
@done:
    stx rs_up_n
    jmp s7b_queue

; --- Arthur --------------------------------------------------------------------------
; The arcade frames face right; facing left mirrors them, as the arcade's left frames
; are the right ones mirrored.
rp_kind_stand = 0
rp_kind_walk = 1
rp_kind_throw = 2
rp_kind_crouch = 3
rp_kind_crouch_throw = 4
rp_kind_jump = 5
rp_kind_jump_up = 6
rp_kind_ladder = 7
rp_kind_ladder_still = 8
rp_kind_hit = 9
rp_kind_fly_dead = 10
rp_kind_fall_apart = 11
rp_kind_bones = 12
rp_kind_frog = 13
rp_kind_clear = 14

; Animation starts by kind, armoured then naked. The hurt flies as $9913 (one frame, naked);
; the death's flight $9927 turns to bones every other frame ($992D).
rp_start_lo:
    .byte <rf_9596, <rf_9596, <rf_965A, <rf_9732, <rf_966E, <rf_96DE, <rf_970A, <rf_9213, <rf_9213
    .byte <rf_9913, <rf_9927, <rf_9947, <rf_9ABE, <rf_9779, <rf_7374
    .byte <rf_95F2, <rf_95F2, <rf_969A, <rf_9746, <rf_96A8, <rf_96F2, <rf_96F2, <rf_9221, <rf_9221
    .byte <rf_9913, <rf_9927, <rf_9947, <rf_9ABE, <rf_9779, <rf_7374
rp_start_hi:
    .byte >rf_9596, >rf_9596, >rf_965A, >rf_9732, >rf_966E, >rf_96DE, >rf_970A, >rf_9213, >rf_9213
    .byte >rf_9913, >rf_9927, >rf_9947, >rf_9ABE, >rf_9779, >rf_7374
    .byte >rf_95F2, >rf_95F2, >rf_969A, >rf_9746, >rf_96A8, >rf_96F2, >rf_96F2, >rf_9221, >rf_9221
    .byte >rf_9913, >rf_9927, >rf_9947, >rf_9ABE, >rf_9779, >rf_7374
; Kinds that show their first frame only.
rp_still:
    .byte 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1

; A = Arthur's kind this frame.
rp_choose:
    lda ap_clear_seq
    beq @not_clear
    ldy ap_state
    cpy #ap_state_air
    beq @not_clear
    cmp #2
    beq @clear_pose
    ; Steps 1 & 3 ($7350 / $738B): walk right toward and through the castle door.
    lda #rp_kind_walk
    rts
@clear_pose:
    ; Step 2 ($7369): wait 60 frames in the arcade $7374 pose while the door opens.
    lda #rp_kind_clear
    rts
@not_clear:
    lda ap_state
    cmp #ap_state_dead
    bne :+
    lda #rp_kind_bones
    rts
:
    cmp #ap_state_knockback
    bne @not_hit
    lda ap_kb_dying
    bne :+
    lda #rp_kind_hit
    rts
:
    lda ap_kb_step
    cmp #3
    bcs :+
    lda #rp_kind_fly_dead
    rts
:
    cmp #5
    bcs :+
    lda #rp_kind_fall_apart
    rts
:
    lda #rp_kind_bones
    rts
@not_hit:
    lda ap_frog_timer
    ora ap_frog_timer+1
    beq @not_frog
    lda #rp_kind_frog
    rts
@not_frog:
    lda ap_state
    cmp #ap_state_ladder
    bne @not_ladder
    lda player_feet
    cmp rp_prev_feet
    beq :+
    lda #rp_kind_ladder
    rts
:
    lda #rp_kind_ladder_still
    rts
@not_ladder:
    cmp #ap_state_air
    bne @ground
    lda ap_air_dir
    bne :+
    lda #rp_kind_jump_up
    rts
:
    lda #rp_kind_jump
    rts
@ground:
    lda ap_crouch
    beq @standing
    lda ap_shoot_lock
    beq :+
    lda #rp_kind_crouch_throw
    rts
:
    lda #rp_kind_crouch
    rts
@standing:
    lda ap_shoot_lock
    beq :+
    lda #rp_kind_throw
    rts
:
    ; A horizontal platform moves Arthur's world X even with neutral input.
    ; Use his walking direction while riding, including when he walks against it.
    ldx ap_riding_plat
    bmi @ground_motion
    lda plat_type,x
    cmp #plat_moving_h
    beq :+
    cmp #plat_path_h
    bne @ground_motion
:
    lda ap_move_dir
    bne @walk
@stand:
    lda #rp_kind_stand
    rts
@ground_motion:
    lda player_x
    cmp rp_prev_x
    bne @walk
    lda player_x+1
    cmp rp_prev_x+1
    beq @stand
@walk:
    lda #rp_kind_walk
    rts

rp_draw_player:
    jsr rp_choose
    sta rs_tmp+2
    ; A new throw restarts the throw pose.
    lda ap_shoot_lock
    cmp rp_prev_lock
    beq :+
    bcc :+
    lda #$ff
    sta rp_kind
    sta rp_prev_armor
:
    ; Reload animation whenever kind or armor state changes.
    lda ap_armor
    cmp rp_prev_armor
    beq :+
    sta rp_prev_armor
    lda #$ff
    sta rp_kind
:
    lda rs_tmp+2
    cmp rp_kind
    beq @same
    sta rp_kind
    ldx #0
    lda ap_armor
    cmp #ap_armor_full
    beq :+
    ldx #15                     ; naked table offset (15 kinds)
:
    txa
    clc
    adc rp_kind
    tax
    lda rp_start_lo,x
    sta rp_next
    lda rp_start_hi,x
    sta rp_next+1
    lda #0
    sta rp_cnt
    beq @step
@same:
    ldx rp_kind
    lda rp_still,x
    bne @shown
    ; The frog hops $9779 -> $977F -> $9785 -> $978B only while he moves (arcade
    ; measurement); standing still he sits on $9779.
    cpx #rp_kind_frog
    bne @step
    lda player_x
    cmp rp_prev_x
    bne @step
    lda player_x+1
    cmp rp_prev_x+1
    bne @step
    lda #<rf_9779
    sta rp_next
    lda #>rf_9779
    sta rp_next+1
    lda #0
    sta rp_cnt
@step:
    lda rp_next
    sta rs_a_next
    lda rp_next+1
    sta rs_a_next+1
    lda rp_cnt
    sta rs_a_cnt
    lda rp_cur
    sta rs_a_cur
    lda rp_cur+1
    sta rs_a_cur+1
    jsr rs_anim_step
    lda rs_a_cur
    sta rp_cur
    lda rs_a_cur+1
    sta rp_cur+1
    lda rs_a_next
    sta rp_next
    lda rs_a_next+1
    sta rp_next+1
    lda rs_a_cnt
    sta rp_cnt
@shown:
    lda player_x
    sta rp_prev_x
    lda player_x+1
    sta rp_prev_x+1
    lda player_feet
    sta rp_prev_feet
    lda ap_shoot_lock
    sta rp_prev_lock
    ; The blink after a hit: every other frame shows nothing ($8EFD).
    lda ap_state
    cmp #ap_state_knockback
    beq :+
    lda ap_invuln
    and #1
    beq :+
    rts
:
    lda rp_cur
    sta rs_fid
    lda rp_cur+1
    sta rs_fid+1
    lda player_left
    beq :+
    lda #$40
:
    ; Ladder animations ($9213/$9219 armored, $9221/$9227 naked) already alternate both sides.
    ldx rp_kind
    cpx #rp_kind_ladder
    bcc :+
    cpx #rp_kind_ladder_still + 1
    bcs :+
    lda #0
:
    sta rs_mirror
    lda #$ff
    sta rs_pal
    lda player_x
    ldx player_x+1
    jsr rs_set_x
    lda player_feet
    ldx ap_player_y_hi
    jsr rs_set_fc_y
    lda rp_last
    sta rs_last
    lda rp_last+1
    sta rs_last+1
    jsr rs_draw_or_last
    lda rs_missing
    bne :+
    lda rs_fid
    sta rp_last
    lda rs_fid+1
    sta rp_last+1
:
    rts

.segment "WRAM"
rp_last: .res 2
.segment "BANK7"

; --- Shots ---------------------------------------------------------------------------
; Frames by FC weapon (lance, dagger, torch, cross, axe), facing right.
rs_shot_frames_lo:
    .byte <rf_9D7B, <rf_9DB1, <rf_9D45, <rf_9D87, <rf_9D91
rs_shot_frames_hi:
    .byte >rf_9D7B, >rf_9DB1, >rf_9D45, >rf_9D87, >rf_9D91
; The spinning torch and axe: four frames each, 3 frames apiece (duration 2).
rs_torch_lo: .byte <rf_9D45, <rf_9D48, <rf_9D4B, <rf_9D4E
rs_torch_hi: .byte >rf_9D45, >rf_9D48, >rf_9D4B, >rf_9D4E
rs_axe_lo: .byte <rf_9D91, <rf_9D94, <rf_9D97, <rf_9D9A
rs_axe_hi: .byte >rf_9D91, >rf_9D94, >rf_9D97, >rf_9D9A
; Lance up, lance down, dagger up, dagger down (opt_vshot).
rs_vshot_lo: .byte <rf_F101, <rf_F102, <rf_F103, <rf_F104
rs_vshot_hi: .byte >rf_F101, >rf_F102, >rf_F103, >rf_F104

rs_draw_shots:
    lda #ap_max_shots
    sta rs_shot_n
    ldx #0
    lda opt_sprite_mode
    beq @shot
    ldx rs_wep_phase
@shot:
    stx rs_shot_i
    lda ps_active,x
    bne @far895
    jmp @next
@far895:
    cmp #ap_shot_spent
    bne @far897
    jmp @next
@far897:
    cmp #2
    bne @flying
    lda ps_kind,x
    cmp #ap_weapon_torch
    bne @flying
    ; The torch's fire on the ground (shape 3): two frames, 4 frames apiece.
    lda rs_frame
    and #4
    beq :+
    lda #<rf_9D67
    ldy #>rf_9D67
    bne @set
:
    lda #<rf_9D61
    ldy #>rf_9D61
    bne @set
@flying:
    lda ps_dir,x                ; up/down lance or dagger (opt_vshot): the turned frames
    beq @side
    lda ps_kind,x
    cmp #ap_weapon_torch
    bcs @side
    asl a
    adc ps_dir,x
    tay
    lda rs_vshot_lo-1,y
    pha
    lda rs_vshot_hi-1,y
    tay
    pla
    jmp @set
@side:
    lda ps_kind,x
    cmp #ap_weapon_torch
    beq @spin_torch
    cmp #ap_weapon_axe
    beq @spin_axe
    tay
    lda rs_shot_frames_lo,y
    pha
    lda rs_shot_frames_hi,y
    tay
    pla
    jmp @set
@spin_torch:
    jsr rs_spin_frame4
    lda rs_torch_lo,y
    pha
    lda rs_torch_hi,y
    tay
    pla
    jmp @set
@spin_axe:
    jsr rs_spin_frame4
    lda rs_axe_lo,y
    pha
    lda rs_axe_hi,y
    tay
    pla
@set:
    sta rs_fid
    sty rs_fid+1
    lda rs_fid
    sta rs_last
    lda rs_fid+1
    sta rs_last+1
    ldx rs_shot_i
    lda #0
    ldy ps_vx,x
    bpl :+
    lda #$40
:
    sta rs_mirror
    lda #$ff
    sta rs_pal
    lda ps_x_lo,x
    pha
    lda ps_x_hi,x
    tax
    pla
    jsr rs_set_x
    ldx rs_shot_i
    lda ps_y,x
    pha
    lda ps_y_hi,x
    tax
    pla
    jsr rs_set_fc_y
    lda opt_sprite_mode
    cmp #2
    bne @emit_shot
    lda rs_cap_wep
    cmp #3
    bcs @next
    inc rs_cap_wep
@emit_shot:
    jsr rs_draw_fg
@next:
    ldx rs_shot_i
    inx
    cpx #ap_max_shots
    bcc :+
    ldx #0
:
    dec rs_shot_n
    beq @far978
    jmp @shot
@far978:
    rts

rs_draw_fg:
    inc rs_no_bg_prio
    jsr rs_draw_or_last
    dec rs_no_bg_prio
    rts

; Y = (rs_frame / 3) & 3 in O(1) via mod-12 binary reduction (12 * 16 = 192, 96, 48, 24, 12).
rs_spin_frame4:
    lda rs_frame
    cmp #192
    bcc :+
    sbc #192
:
    cmp #96
    bcc :+
    sbc #96
:
    cmp #48
    bcc :+
    sbc #48
:
    cmp #24
    bcc :+
    sbc #24
:
    cmp #12
    bcc :+
    sbc #12
:
    ldy #0
    cmp #3
    bcc @done
    iny
    cmp #6
    bcc @done
    iny
    cmp #9
    bcc @done
    iny
@done:
    rts

; --- Moving & falling platforms: authentic Revision G frames per stage/support type ---
;   Stage 1 ($02):            rf_5871 (32x16 grass raft)
;   Stage 2 Tower ($03):      rf_5878 (64x16 blue/white ice elevator & falling ledge)
;   Stage 2 Water ($04):      rf_5885 (32x16 grey stone brick platform)
;   Stage 4 & 5 ($05):        rf_5896 (48x16 eyeball cluster platform)
rs_draw_platforms:
    lda campaign_stage
    cmp #4
    bne :+
    jmp rs_draw_s4_platforms
:
    lda #ap_max_plats
    sta rs_shot_n
    ldx #0
    lda opt_sprite_mode
    beq @plat
    lda rs_frame
    and #(ap_max_plats - 1)
    tax
@plat:
    stx rs_shot_i
    lda plat_type,x
    cmp #plat_moving_h
    bcc @next
    lda campaign_stage
    cmp #2
    beq @plat_s2
    cmp #5
    beq @plat_orb
    lda #<rf_5871
    ldy #>rf_5871
    jmp @plat_set_fid
@plat_s2:
    lda plat_x_hi,x
    cmp #4                      ; Tower ($03) is local X < 1024; Water channels ($04) >= 2432
    bcs @plat_s2_brick
    lda #<rf_5878
    ldy #>rf_5878
    jmp @plat_set_fid
@plat_s2_brick:
    lda #<rf_5885
    ldy #>rf_5885
    jmp @plat_set_fid
@plat_orb:
    lda #<rf_5896
    ldy #>rf_5896
@plat_set_fid:
    sta rs_fid
    sta rs_last
    sty rs_fid+1
    sty rs_last+1
    lda #0
    sta rs_mirror
    lda #$ff                    ; Use each arcade platform frame's own fitted palette
    sta rs_pal
    lda plat_x_lo,x
    pha
    lda plat_x_hi,x
    tax
    pla
    jsr rs_set_x
    ldx rs_shot_i
    ; Arcade support object center is 24 px under where Arthur stands ($9EB8: y_off=24/23/21).
    lda plat_y,x
    clc
    adc #24
    pha
    lda plat_y_hi,x
    adc #0
    tax
    pla
    jsr rs_set_fc_y
    jsr rs_draw_fg
@next:
    ldx rs_shot_i
    inx
    cpx #ap_max_plats
    bcc :+
    ldx #0
:
    dec rs_shot_n
    bne @plat
    rts

; Stage 4: every ball platform on the screen, up to 6 at once in the arcade.
rs_draw_s4_platforms:
    lda #s4_plat_count
    sta rs_shot_n
    ldx #0
    lda opt_sprite_mode
    beq @s4
    lda rs_frame
    and #(s4_plat_count - 1)
    tax
@s4:
    stx rs_shot_i
    lda s4p_x_lo,x
    pha
    lda s4p_x_hi,x
    tax
    pla
    jsr rs_set_x
    lda rs_ox                   ; 48 px wide: on the screen from X = -24 to 280
    clc
    adc #24
    tay
    lda rs_ox+1
    adc #0
    beq @s4_draw
    cmp #1
    bne @s4_next
    cpy #48
    bcs @s4_next
@s4_draw:
    lda #<rf_5896
    sta rs_fid
    sta rs_last
    lda #>rf_5896
    sta rs_fid+1
    sta rs_last+1
    lda #0
    sta rs_mirror
    lda #$ff
    sta rs_pal
    ldx rs_shot_i
    lda s4p_y,x
    clc
    adc #20                     ; The centre is 21 px under Arthur's ($9EB8); rs_set_fc_y adds 1
    ldx #0
    jsr rs_set_fc_y
    jsr rs_draw_fg
@s4_next:
    ldx rs_shot_i
    inx
    cpx #s4_plat_count
    bcc :+
    ldx #0
:
    dec rs_shot_n
    bne @s4
    rts

; --- Objects -------------------------------------------------------------------------
; Coprime stride 7 across all ob_max (20) slots gives every enemy/boss fair OAM
; scanline priority and CHR-RAM streaming budget. Each object retains ob_last_* so
; large boss frames keep showing their last fully-loaded frame until the new frame's
; tiles finish streaming into CHR-RAM.
rs_draw_objects:
    lda opt_sprite_mode
    bne @phase_fair
    lda rs_obj_phase
    clc
    adc #7
    cmp #ob_max
    bcc @phase_store
    sbc #ob_max
    bcs @phase_store
@phase_fair:
    lda rs_obj_phase
    clc
    adc #1
    cmp #ob_max
    bcc @phase_store
    lda #0
@phase_store:
    sta rs_obj_phase
    sta rs_obj_i
    lda #ob_max
    sta rs_obj_n
@obj:
    ldx rs_obj_i
    lda ob_kind,x
    bne @active
    sta ob_last_kind,x
    sta ob_last_l,x
    sta ob_last_h,x
    jmp @next
@active:
    cmp ob_last_kind,x
    beq @same_kind
    sta ob_last_kind,x
    lda #0
    sta ob_last_l,x
    sta ob_last_h,x
@same_kind:
    ; In-place animation countdown when the current frame still has ticks left.
    lda ob_cnt,x
    beq @check_adv
    dec ob_cnt,x
    jmp @use_cur
@check_adv:
    lda ob_nxt_l,x              ; no animation set yet: nothing to draw
    ora ob_nxt_h,x
    ora ob_cur_l,x
    ora ob_cur_h,x
    bne :+
    jmp @next
:
    ; Hold advance if ob_cur is still streaming into CHR-RAM (ob_cur != ob_last)
    ; and this is not a terminating frame (ob_nxt == 0).
    lda ob_nxt_l,x
    ora ob_nxt_h,x
    beq @anim_adv
    lda ob_cur_l,x
    ora ob_cur_h,x
    beq @anim_adv
    lda ob_cur_l,x
    cmp ob_last_l,x
    bne @use_cur
    lda ob_cur_h,x
    cmp ob_last_h,x
    bne @use_cur
@anim_adv:
    lda ob_nxt_l,x
    sta ob_cur_l,x
    sta rs_fid
    lda ob_nxt_h,x
    sta ob_cur_h,x
    sta rs_fid+1
    ora rs_fid
    beq @set_last
    jsr rs_map_fid
    ldx rs_obj_i
    ldy #0
    lda (rs_ptr),y
    sta ob_cnt,x
    iny
    lda (rs_ptr),y
    sta ob_nxt_l,x
    iny
    lda (rs_ptr),y
    sta ob_nxt_h,x
    jmp @set_last
@use_cur:
    lda ob_cur_l,x
    sta rs_fid
    lda ob_cur_h,x
    sta rs_fid+1
@set_last:
    lda ob_last_l,x
    sta rs_last
    lda ob_last_h,x
    sta rs_last+1
@anim_ready:
    ; An empty frame (id 0) draws nothing.
    lda rs_fid
    ora rs_fid+1
    bne :+
    jmp @next
:
    ; Pre-cull off-screen objects before CHR cache resolution:
    ; rs_ox = ob_x - camera_x; skip when outside [-32, +287] -> (rs_ox + 32) >= 320.
    lda ob_xl,x
    sec
    sbc camera_low
    sta rs_ox
    lda ob_xh,x
    sbc camera_high
    sta rs_ox+1
    lda rs_ox
    clc
    adc #32
    tay
    lda rs_ox+1
    adc #0
    beq @x_vis
    cmp #1
    bne @skip_cull
    cpy #64
    bcs @skip_cull
@x_vis:
    lda ob_yl,x
    pha
    lda ob_yh,x
    tax
    pla
    jsr rs_set_arcade_y
    jsr rs_unicorn_y_fix
    ; Skip when rs_oy is outside [-48, +255] -> (rs_oy + 48) >= 304.
    lda rs_oy
    clc
    adc #48
    tay
    lda rs_oy+1
    adc #0
    beq @y_vis
    cmp #1
    bne @skip_cull
    cpy #48
    bcc @y_vis
@skip_cull:
    jmp @next
@y_vis:
    ldx rs_obj_i
    lda opt_sprite_mode
    cmp #2
    bne @cap_ok
    jsr rs_classify_obj
    beq @cap_ok
    cmp #1
    beq @cap_chk_shot
    lda rs_cap_enemy
    cmp #3
    bcs @skip_cull
    inc rs_cap_enemy
    bne @cap_ok
@cap_chk_shot:
    lda rs_cap_eshot
    cmp #3
    bcs @skip_cull
    inc rs_cap_eshot
@cap_ok:
    lda ob_mirror,x
    sta rs_mirror
    lda #$ff
    ldy ob_flash,x
    beq :+
    lda rs_frame
    and #1
    beq :+
    lda #1                      ; the hit flash: every other frame in the red palette
:
    sta rs_pal
    jsr s7b_draw_obj
    ldx rs_obj_i
    lda rs_missing
    bne @after_last_upd
    lda rs_fid
    sta ob_last_l,x
    lda rs_fid+1
    sta ob_last_h,x
@after_last_upd:
    ; A pot carrier shows its pot above it.
    lda ob_carry,x
    beq @next
    lda #<rf_E5B3
    sta rs_fid
    sta rs_last
    lda #>rf_E5B3
    sta rs_fid+1
    sta rs_last+1
    lda #0
    sta rs_mirror
    lda rs_oy
    sec
    sbc #20
    sta rs_oy
    bcs :+
    dec rs_oy+1
:
    jsr rs_draw_or_last
@next:
    lda opt_sprite_mode
    beq @next_inc1
    lda rs_frame
    and #1
    bne @next_sub7
    lda rs_obj_i
    clc
    adc #7
    cmp #ob_max
    bcc @next_store
    sbc #ob_max
    bcs @next_store
@next_inc1:
    lda rs_obj_i
    clc
    adc #1
    cmp #ob_max
    bcc @next_store
    lda #0
    beq @next_store
@next_sub7:
    lda rs_obj_i
    sec
    sbc #7
    bcs @next_store
    adc #ob_max
@next_store:
    sta rs_obj_i
    dec rs_obj_n
    beq @far1142
    jmp @obj
@far1142:
    rts

; The Unicorn frames ($4F7D..) reach 23 px below the object point, 8 px lower than
; the other grounded enemies (zombie: 15), so on the ground line its hooves sank
; 8 px into the floor. Raise the drawn Stage 1 (kind 7) / Stage 2 (kind 8) Unicorn
; 8 px; its logic Y (hits, ground probe, landing) is unchanged. Returns X = rs_obj_i.
rs_unicorn_y_fix:
    ldx rs_obj_i
    lda campaign_stage
    cmp #3
    bcs @done
    adc #6                      ; C clear: stage 1 -> 7, stage 2 -> 8
    cmp ob_kind,x
    bne @done
    lda rs_oy
    sec
    sbc #8
    sta rs_oy
    bcs @done
    dec rs_oy+1
@done:
    rts

; Classify ob_kind,x for CAP 3 mode (preserves X).
; Returns A: 0 = priority (boss/item/key/boom/popup/disc), 1 = enemy shot, 2 = regular enemy.
rs_classify_obj:
    lda ob_kind,x
    ldy campaign_stage
    cpy #2
    beq @cls_s2
    cpy #3
    beq @cls_s34
    cpy #4
    beq @cls_s34
    cpy #5
    bcs @cls_s567
    ; Stage 1: shot=9, priority=7 (Unicorn) or >=10 (item/boom/popup/disc/key/spark)
    cmp #9
    beq @ret_shot
    cmp #7
    beq @ret_prio
    cmp #10
    bcs @ret_prio
    bcc @ret_enemy
@cls_s2:
    ; Stage 2: shot=9, priority=8 (Unicorn) or >=10
    cmp #9
    beq @ret_shot
    cmp #8
    bcs @ret_prio
    bcc @ret_enemy
@cls_s34:
    ; Stage 3-4: shot=10, priority=9 (Dragon) or 11..16 (17=Magician is enemy)
    cmp #10
    beq @ret_shot
    cmp #9
    beq @ret_prio
    cmp #11
    bcc @ret_enemy
    cmp #17
    bcc @ret_prio
    bcs @ret_enemy
@cls_s567:
    ; Stage 5-7: shot=11, priority=5 (Satan), 9 (Dragon), 10 (Astaroth), >=12
    cmp #11
    beq @ret_shot
    cmp #5
    beq @ret_prio
    cmp #9
    beq @ret_prio
    cmp #10
    beq @ret_prio
    cmp #12
    bcs @ret_prio
@ret_enemy:
    lda #2
    rts
@ret_shot:
    lda #1
    rts
@ret_prio:
    lda #0
    rts

; ============================================================================
; Boss Pre-loading (all stages, forced blank) in BANK7
; ============================================================================
rs_preload_boss_b7:
    lda demo_active
    beq :+
    rts
:
    lda campaign_stage
    bne :+
    rts
:
    cmp #8
    bcc :+
    rts
:
    lda prg_bank0
    pha
    ldx campaign_stage
    lda rs_pl_start_tbl,x
    sta rs_tmp+2                ; current index in rs_pl_frames (word index)
    lda rs_pl_end_tbl,x
    sta rs_tmp+3                ; end index (exclusive)
@pl_frame:
    lda rs_tmp+2
    cmp rs_tmp+3
    bne :+
    jmp @pl_frames_done
:
    asl a
    tax
    lda rs_pl_frames,x
    sta rs_fid
    lda rs_pl_frames+1,x
    sta rs_fid+1
    jsr rs_map_fid
    ldy #3
    lda (rs_ptr),y
    sta rs_count
    lda #0
    sta rs_pi
@pl_piece:
    jsr rs_map_fid
    lda rs_pi
    asl a
    asl a
    clc
    adc #5                      ; piece+1 = left
    tay
    lda (rs_ptr),y
    sta rs_px                   ; save piece left
    iny
    lda (rs_ptr),y              ; tid_lo
    sta rs_tid
    iny
    lda (rs_ptr),y              ; attr
    sta rs_py                   ; save piece attr
    lsr a
    lsr a
    and #$07
    sta rs_tid+1
    ; Check if tid is already resident in rs_tile_slot_0..4
    ldy rs_tid
    lda rs_tid+1
    beq @pl_chk0
    cmp #1
    beq @pl_chk1
    cmp #2
    beq @pl_chk2
    cmp #3
    beq @pl_chk3
    lda rs_tile_slot_4,y
    jmp @pl_chk_done
@pl_chk0:
    lda rs_tile_slot_0,y
    jmp @pl_chk_done
@pl_chk1:
    lda rs_tile_slot_1,y
    jmp @pl_chk_done
@pl_chk2:
    lda rs_tile_slot_2,y
    jmp @pl_chk_done
@pl_chk3:
    lda rs_tile_slot_3,y
@pl_chk_done:
    beq @pl_alloc
    jmp @pl_next_piece
@pl_alloc:
    ; Allocate next sequential sprite slot from rs_clock and upload 32B to $1000+slot*32
    ldx rs_clock
    stx rs_ptile
    inc rs_clock
    txa
    clc
    adc #1
    ldy rs_tid
    ldx rs_tid+1
    beq @pl_s0
    cpx #1
    beq @pl_s1
    cpx #2
    beq @pl_s2
    cpx #3
    beq @pl_s3
    sta rs_tile_slot_4,y
    jmp @pl_reg
@pl_s0:
    sta rs_tile_slot_0,y
    jmp @pl_reg
@pl_s1:
    sta rs_tile_slot_1,y
    jmp @pl_reg
@pl_s2:
    sta rs_tile_slot_2,y
    jmp @pl_reg
@pl_s3:
    sta rs_tile_slot_3,y
@pl_reg:
    ldx rs_ptile
    lda rs_tid
    sta rs_slot_lo,x
    lda rs_tid+1
    sta rs_slot_hi,x
    lda #0
    sta rs_slot_stamp,x
    ; Compute PPU sprite dest $1000 + slot*32 and upload 32 bytes
    lda rs_ptile
    pha
    lsr a
    lsr a
    lsr a
    ora #>chr_sprite_address
    sta $2006
    pla
    asl a
    asl a
    asl a
    asl a
    asl a
    sta $2006
    jsr rs_pl_copy_32
@pl_next_piece:
    inc rs_pi
    lda rs_pi
    cmp rs_count
    beq :+
    jmp @pl_piece
:
    inc rs_tmp+2
    jmp @pl_frame
@pl_frames_done:
@pl_done:
    pla
    jmp select_bank0

; Copy 32 bytes of sprite tile (rs_tid) from revg_spr_tile_bank to PPU $2007.
rs_pl_copy_32:
    lda rs_tid+1
    clc
    adc #revg_spr_tile_bank
    jsr select_bank0
    lda rs_tid
    pha
    lsr a
    lsr a
    lsr a
    ora #$80
    sta rs_lptr2+1
    pla
    asl a
    asl a
    asl a
    asl a
    asl a
    sta rs_lptr2
    ldy #0
:
    lda (rs_lptr2),y
    sta $2007
    iny
    cpy #32
    bne :-
    rts

rs_pl_start_tbl:
    .byte 0, 0, 0, 2, 2, 4, 4, 7
rs_pl_end_tbl:
    .byte 0, 2, 2, 4, 4, 7, 7, 13
rs_pl_frames:
    .word rf_4FAB, rf_4F7D                                      ; 0..1: S1/S2 Unicorn
    .word rf_5344, rf_53B4                                      ; 2..3: S3/S4 Dragon
    .word rf_4E2B, rf_4E36, rf_4EA9                             ; 4..6: S5/S6 Satan
    .word rf_54C8, rf_54DA, rf_54EC, rf_54FE, rf_5512, rf_553A  ; 7..12: S7 Astaroth (all 6)
