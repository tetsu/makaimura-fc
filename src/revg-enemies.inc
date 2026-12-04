; Stage 1 enemies, items and effects (REVG_STAGE1), in Bank 6 at $C000. Bank 3 (the
; player) stays at $A000 and the stage at $8000, so the terrain probes and the player's
; hit and score routines are called directly. The objects are drawn in Bank 7
; (revg-objects.inc) with the arcade frames.
;
; The behaviour follows docs/revision-g-enemy-behaviour.md (difficulty row 0, the
; default DIP): states, speeds, hit boxes, durability and points. The placement is the
; arcade's (revg-section0-spawns.inc): the placed enemies come in when the camera gets
; near them, and each page's group starts its type's pattern.

ok_none = 0
ok_zombie = 1
ok_crow = 2
ok_plant = 3
ok_pig = 4
ok_knight = 5
ok_arremer = 6
ok_unicorn = 7
ok_magician = 8
ok_shot = 9                     ; enemy shot: ob_var 0 straight, 1 the spell
ok_item = 10                    ; ob_var = arcade item kind
ok_boom = 11                    ; explosion; ob_carry = drop a pot item at the end
ok_popup = 12                   ; score picture
ok_disc = 13                    ; support $00 variants 2-3
ok_trigger = 14                 ; support $00 variants 0-1 (hidden)
ok_key = 15
ok_spark = 16                   ; a shot bouncing off the knight's shield
ok_kinds = 17

ofl_shootable = $01
ofl_harmful = $02
ofl_shield = $80

.segment "ZEROPAGE"
oz_mul: .res 2
.assert <oz_mul <> $ff, error, "Indirect jump pointer must not straddle page boundary"
oz_t0: .res 1
oz_t1: .res 1
oz_t2: .res 1
oz_t3: .res 1
oz_dx: .res 2                   ; player X - object X
oz_dy: .res 2                   ; object Y - player Y (arcade, up)
oz_py: .res 2                   ; the player's arcade Y
oz_obj: .res 1

.segment "WRAM"
oz_rng: .res 1
oz_reg_page: .res 1
oz_fix_used: .res 2
oz_fix_next: .res 1
oz_sup_used: .res 2
oz_sup_next: .res 1
oz_kind_cnt: .res ok_kinds
oz_sch_pat: .res 4              ; $ff: idle
oz_sch_rec: .res 4
oz_sch_end: .res 4
oz_sch_wait: .res 4
oz_sch_once: .res 4
oz_cd_idx: .res 4               ; arcade bank4:$5DED wave cooldown table index per scheduler
oz_spawns: .res 1
oz_drop_sel: .res 1
oz_key_timer: .res 1
oz_boss_seen: .res 1

.segment "BANK6"
revg_enemy_init_vec   = $c001
revg_enemy_update_vec = $c004
revg_enemy_shot_vec   = $c007
.assert * = $c001, lderror, "BANK6 jump table must start at $C001"
    jmp revg_objects_init
    jmp revg_update_objects
    jmp ap_shot_check_enemies

; --- Per-kind tables -----------------------------------------------------------------
;                 -   zom crow plnt pig knt arr uni mag shot item boom pop disc trig key spark
ok_hp:     .byte 0, 0,  0,   0,   0,  0,  2,  9,  0,  0,  0,   0,   0,  0,   0,   0,  0
ok_points: .byte 0, 2,  1,   1,   1,  1, 10, 20, 20,  0,  0,   0,   0,  0,   0,   0,  0
; Shot box (docs: "自弾との当たり"): X half width, Y range of object Y - shot Y.
ok_sx:     .byte 0, 12, 12,  12,  12, 12, 10, 16, 12,  0,  0,   0,   0,  0,   0,   0,  0
ok_sylo:   .byte 0,$EE,$F0,$F0, $F0,$F0,$F3,$EB,$F3,  0,  0,   0,   0,  0,   0,   0,  0
ok_syhi:   .byte 0, 10,  8,  16,  16, 16, 13, 21, 13,  0,  0,   0,   0,  0,   0,   0,  0
; Player box, standing: X half width, Y range of object Y - player Y (arcade $F0CA/$F4FE).
ok_px:     .byte 0,  9, 10,  10,  14, 10, 16, 23, 30,  6,  0,   0,   0,  0,   0,   0,  0
ok_pylo:   .byte 0,$ED,$F8,$F2, $F2,$EC,$ED,$E2,$E2,$F6,  0,   0,   0,  0,   0,   0,  0
ok_pyhi:   .byte 0, 19,  8,  14,  14, 20, 19, 30, 30, 10,  0,   0,   0,  0,   0,   0,  0
; Update routines.
ok_update_lo:
    .byte <ob_free_rts, <oz_zombie, <oz_crow, <oz_plant, <oz_pig, <oz_knight, <oz_arremer
    .byte <oz_unicorn, <oz_magician, <oz_shot, <oz_item, <oz_boom, <oz_popup, <oz_disc
    .byte <oz_trigger, <oz_key, <oz_boom
ok_update_hi:
    .byte >ob_free_rts, >oz_zombie, >oz_crow, >oz_plant, >oz_pig, >oz_knight, >oz_arremer
    .byte >oz_unicorn, >oz_magician, >oz_shot, >oz_item, >oz_boom, >oz_popup, >oz_disc
    .byte >oz_trigger, >oz_key, >oz_boom

.include "revg-section0-spawns.inc"

; Types the schedulers count, with their limits (bank4:$4240 row 0; the zombie at 2,
; the FC's sprite budget, docs/revision-g-sprites.md).
; Arcade bank4:$5DED inter-wave cooldown tables (row 0, 7 entries each, wrapping):
;   sched 0 (zombie $0B, $5EED): 60, 100, 20, 80, 20, 60, 80
;   sched 1 (knight $03, $5E9F): 20, 20, 20, 20, 20, 20, 20
;   sched 2 (ghost  $00, $5E6D): 60, 100, 120, 80, 100, 60, 240
oz_cd_base: .byte 0, 7, 14, 7
oz_cd_table:
    .byte 60, 100, 20, 80, 20, 60, 80
    .byte 20, 20, 20, 20, 20, 20, 20
    .byte 60, 100, 120, 80, 100, 60, 240

oz_sch_limit: .byte 2, 3, 3, 1

; round(127 * sin(i * 90 / 64)), i = 0-64.
oz_sine:
    .byte 0, 3, 6, 9, 12, 16, 19, 22, 25, 28, 31, 34, 37, 40, 43, 46, 49, 51, 54, 57, 60, 63
    .byte 65, 68, 71, 73, 76, 78, 81, 83, 85, 88, 90, 92, 94, 96, 98, 100, 102, 104, 106, 107
    .byte 109, 111, 112, 113, 115, 116, 117, 118, 120, 121, 122, 122, 123, 124, 125, 125, 126
    .byte 126, 126, 127, 127, 127, 127

; --- Set-up ----------------------------------------------------------------------------
revg_objects_init:
    ldx #ob_max - 1
    lda #0
:
    sta ob_kind,x
    sta ob_flags,x
    dex
    bpl :-
    ldx #ok_kinds - 1
:
    sta oz_kind_cnt,x
    dex
    bpl :-
    sta oz_fix_used
    sta oz_fix_used+1
    sta oz_sup_used
    sta oz_sup_used+1
    sta oz_fix_next
    sta oz_sup_next
    sta oz_spawns
    sta oz_drop_sel
    sta oz_key_timer
    sta oz_boss_seen
    sta ap_mag_req
    sta ap_frog_timer
    sta ap_frog_timer+1
    ldx #revg_tomb_count - 1
    lda #15                     ; arcade $E26D: 15 hits per tombstone spawns Magician
:
    sta ap_tomb_hits,x
    dex
    bpl :-
    lda #$ff
    sta oz_reg_page
    ldx #3
:
    sta oz_sch_pat,x
    dex
    bpl :-
    lda oz_rng
    bne :+
    lda #$5a
    sta oz_rng
:
    rts

; --- The frame -----------------------------------------------------------------------
revg_update_objects:
    jsr oz_player_y
    jsr oz_register_pages
    jsr oz_place_fixed
    jsr oz_run_schedulers
    jsr oz_check_magician
    ldx #0
@obj:
    stx oz_obj
    lda ob_kind,x
    beq @next
    lda ob_flash,x
    beq :+
    dec ob_flash,x
:
    ldy ob_kind,x
    lda ok_update_lo,y
    sta oz_mul
    lda ok_update_hi,y
    sta oz_mul+1
    jsr @call
    ldx oz_obj
    lda ob_kind,x
    beq @next
    jsr oz_range_check
@next:
    ldx oz_obj
    inx
    cpx #ob_max
    bne @obj
    jsr oz_player_contact
    jmp oz_key_wait
@call:
    jmp (oz_mul)

ob_free_rts:
    rts

; The player's arcade Y ((stage_cam_y_max_page * 256 + 254) - feet).
oz_player_y:
    lda #254
    sec
    sbc player_feet
    sta oz_py
    lda stage_cam_y_max_page
    sbc ap_player_y_hi
    sta oz_py+1
    rts

; oz_dx = player X - X, oz_dy = Y - player Y; A = oz_dx low.
oz_rel_player:
    lda ob_yl,x
    sec
    sbc oz_py
    sta oz_dy
    lda ob_yh,x
    sbc oz_py+1
    sta oz_dy+1
    lda player_x
    sec
    sbc ob_xl,x
    sta oz_dx
    lda player_x+1
    sbc ob_xh,x
    sta oz_dx+1
    lda oz_dx
    rts

; A = |oz_dx| (255 when farther), Y = |oz_dy| likewise.
oz_abs_d:
    lda oz_dy+1
    bmi @dyn
    bne @dyfar
    ldy oz_dy
    jmp @dx
@dyn:
    cmp #$ff
    bne @dyfar
    lda oz_dy
    eor #$ff
    clc
    adc #1
    tay
    bne @dx
    ldy #255
    bne @dx
@dyfar:
    ldy #255
@dx:
    lda oz_dx+1
    bmi @dxn
    bne @dxfar
    lda oz_dx
    rts
@dxn:
    cmp #$ff
    bne @dxfar
    lda oz_dx
    eor #$ff
    clc
    adc #1
    bne :+
    lda #255
:
    rts
@dxfar:
    lda #255
    rts

; Face the player: ob_dir 0 (right) when the player is to the right.
oz_face_player:
    jsr oz_rel_player
    lda #0
    ldy oz_dx+1
    bpl :+
    lda #1
:
    sta ob_dir,x
    rts

oz_random:
    lda oz_rng
    asl a
    bcc :+
    eor #$1d
:
    sta oz_rng
    rts

; A x Y -> oz_mul (16 bits).
oz_mul8:
    sta oz_t3
    sty oz_t2
    lda #0
    sta oz_mul+1
    ldy #8
:
    asl a
    rol oz_mul+1
    asl oz_t3
    bcc :+
    clc
    adc oz_t2
    bcc :+
    inc oz_mul+1
:
    dey
    bne :--
    sta oz_mul
    rts

; A = phase (0-255) -> A = sin * 127, signed.
oz_sin:
    tay
    and #$7f
    cmp #65
    bcc :+
    eor #$7f
    adc #0                      ; 128 - phase (C is set by the compare)
:
    tay
    lda oz_sine,y
    pha
    tya
    pla
    rts

; A = phase, Y = amplitude (px) -> oz_mul = amplitude * sin / 128, signed 16 bits.
oz_swing:
    sta oz_t0
    sty oz_t1
    and #$7f
    cmp #65
    bcc :+
    eor #$7f
    adc #0
:
    tay
    lda oz_sine,y
    ldy oz_t1
    jsr oz_mul8
    asl oz_mul
    rol oz_mul+1                ; amplitude * sin * 2 / 256
    lda oz_mul+1
    sta oz_mul
    lda #0
    sta oz_mul+1
    lda oz_t0
    bpl :+
    lda #0
    sec
    sbc oz_mul
    sta oz_mul
    lda #0
    sbc #0
    sta oz_mul+1
:
    rts

; --- Movement --------------------------------------------------------------------------
; Add the speeds to the position.
ob_move:
    lda ob_xf,x
    clc
    adc ob_vxf,x
    sta ob_xf,x
    lda ob_vxi,x
    tay
    adc ob_xl,x
    sta ob_xl,x
    tya
    and #$80
    beq :+
    lda #$ff
:
    adc ob_xh,x
    sta ob_xh,x
    lda ob_yf,x
    clc
    adc ob_vyf,x
    sta ob_yf,x
    lda ob_vyi,x
    tay
    adc ob_yl,x
    sta ob_yl,x
    tya
    and #$80
    beq :+
    lda #$ff
:
    adc ob_yh,x
    sta ob_yh,x
    rts

; A = speed fraction, Y = whole px: set ob_vx toward ob_dir.
ob_set_vx_dir:
    sta oz_t0
    sty oz_t1
    lda ob_dir,x
    beq @right
    lda #0
    sec
    sbc oz_t0
    sta ob_vxf,x
    lda #0
    sbc oz_t1
    sta ob_vxi,x
    rts
@right:
    lda oz_t0
    sta ob_vxf,x
    lda oz_t1
    sta ob_vxi,x
    rts

ob_stop:
    lda #0
    sta ob_vxf,x
    sta ob_vxi,x
    sta ob_vyf,x
    sta ob_vyi,x
    rts

; A/Y = animation start (frame id): shown from the next draw.
ob_anim:
    sta ob_nxt_l,x
    tya
    sta ob_nxt_h,x
    lda #0
    sta ob_cnt,x
    rts

; A/Y = the right-facing animation, oz_t2/oz_t3 = the left one: by ob_dir.
ob_anim_dir:
    pha
    lda ob_dir,x
    beq :+
    pla
    lda oz_t2
    ldy oz_t3
    jmp ob_anim
:
    pla
    jmp ob_anim

; C set when the ground (or a floor, a ladder top) is just under the object point.
; The ground's surface puts the object point at 254 - surface, like the player.
oz_on_ground:
    lda ob_xl,x
    sta ap_probe_x
    lda ob_xh,x
    sta ap_probe_x+1
    lda #255
    sec
    sbc ob_yl,x
    sta ap_probe_y
    lda stage_cam_y_max_page
    sbc ob_yh,x
    sta ap_probe_y_hi
    bmi @no
    txa
    pha
    jsr ap_tile_type_at
    sta oz_t0
    pla
    tax
    lda oz_t0
    cmp #tile_type_solid
    beq @yes
    cmp #tile_type_oneway
    beq @yes
@no:
    clc
    rts
@yes:
    sec
    rts

; Put the object on the surface of the tile oz_on_ground found.
oz_snap_ground:
    lda ap_probe_y
    and #$f0
    sta oz_t0
    lda #254
    sec
    sbc oz_t0
    sta ob_yl,x
    lda stage_cam_y_max_page
    sbc ap_probe_y_hi
    sta ob_yh,x
    lda #0
    sta ob_yf,x
    sta ob_vyf,x
    sta ob_vyi,x
    rts

; Fall at up to 4 px a frame; C set on landing.
oz_fall:
    lda ob_vyi,x
    bpl @accel
    cmp #$fc
    bcc @move
@accel:
    lda ob_vyf,x
    sec
    sbc #$40
    sta ob_vyf,x
    lda ob_vyi,x
    sbc #0
    sta ob_vyi,x
@move:
    jsr ob_move
    lda ob_vyi,x
    bpl @air
    jsr oz_on_ground
    bcc @air
    jsr oz_snap_ground
    sec
    rts
@air:
    clc
    rts

; --- Slots -----------------------------------------------------------------------------
; X = a free object, C set when there is none.
ob_alloc:
    ldx #0
:
    lda ob_kind,x
    beq @found
    inx
    cpx #ob_max
    bne :-
    sec
    rts
@found:
    lda #0
    sta ob_state,x
    sta ob_step,x
    sta ob_t0,x
    sta ob_t1,x
    sta ob_t2,x
    sta ob_xf,x
    sta ob_yf,x
    sta ob_flash,x
    sta ob_hp,x
    sta ob_var,x
    sta ob_flags,x
    sta ob_dir,x
    sta ob_aux,x
    sta ob_aux2,x
    sta ob_carry,x
    sta ob_mirror,x
    sta ob_cur_l,x
    sta ob_cur_h,x
    sta ob_nxt_l,x
    sta ob_nxt_h,x
    sta ob_cnt,x
    jsr ob_stop
    lda #$ff
    sta ob_src,x
    clc
    rts

; Release object slot X, updating live kind count and clearing collision flags. Preserves X.
ob_free:
    ldy ob_kind,x
    beq @already
    lda oz_kind_cnt,y
    sec
    sbc #1
    sta oz_kind_cnt,y
@already:
    lda #0
    sta ob_kind,x
    sta ob_flags,x
    rts

; Count the objects of kind A: Y = count in O(1).
oz_count_kind:
    tay
    lda oz_kind_cnt,y
    tay
    rts

; Spawn kind A with variant Y at (oz_t0/oz_t1 = X, oz_t2/oz_t3 = Y). X = the object or
; C set. Every sixth enemy carries a pot ($EB02).
oz_spawn:
    pha
    tya
    pha
    jsr ob_alloc
    pla
    tay
    pla
    bcs @none
    sta ob_kind,x
    tya
    sta ob_var,x
    lda oz_t0
    sta ob_xl,x
    lda oz_t1
    sta ob_xh,x
    lda oz_t2
    sta ob_yl,x
    lda oz_t3
    sta ob_yh,x
    ldy ob_kind,x
    lda oz_kind_cnt,y
    clc
    adc #1
    sta oz_kind_cnt,y
    lda ok_hp,y
    sta ob_hp,x
    cpy #ok_magician + 1
    bcs @done
    cpy #ok_unicorn
    beq @done
    cpy #ok_arremer
    beq @done
    cpy #ok_plant
    beq @done
    inc oz_spawns
    lda oz_spawns
    cmp #6
    bcc @done
    lda #0
    sta oz_spawns
    lda #1
    sta ob_carry,x
@done:
    clc
@none:
    rts

; Remove objects far from the camera ($8DC5: X outside camera X - 128 to + 383).
oz_range_check:
    lda ob_kind,x
    cmp #ok_unicorn
    beq @keep
    cmp #ok_arremer
    beq @keep
    cmp #ok_plant               ; arcade Plant never despawns offscreen
    beq @keep
    cmp #ok_key
    beq @keep
    lda ob_xl,x
    sec
    sbc camera_low
    sta oz_t0
    lda ob_xh,x
    sbc camera_high
    sta oz_t1
    ; In range when -128 <= X - camera < 384: add 128, then 0 to 511.
    lda oz_t0
    clc
    adc #128
    lda oz_t1
    adc #0
    cmp #2
    bcc @keep
    jmp ob_free
@keep:
    rts

; --- Placement -------------------------------------------------------------------------
; When camera_high enters a new page (forward or backward), replace active schedulers
; with that page's arcade group so previous zones (zombies, knights, ghosts) stop cleanly.
oz_register_pages:
    lda camera_high
    cmp #revg_page_count
    bcc :+
    lda #revg_page_count - 1
:
    cmp oz_reg_page
    beq @done
    sta oz_reg_page
    ; Clear previous page's schedulers before loading the new page's group.
    ldx #3
    lda #$ff
:
    sta oz_sch_pat,x
    dex
    bpl :-
    lda oz_reg_page
    asl a
    asl a
    asl a
    clc
    adc oz_reg_page             ; 9 bytes a page
    tay
    lda #3
    sta oz_t3
@entry:
    lda revg_page_groups,y
    beq @done
    sec
    sbc #1
    tax                         ; scheduler
    lda revg_page_groups+2,y
    and #2                      ; once-only entry (e.g. Page 12 boss)?
    beq @load_entry
    lda oz_boss_seen
    ora oz_kind_cnt + ok_unicorn
    ora ap_key_collected
    bne @skip_entry
    ; Arcade $8DE7: entering Page 12 ($00C) immediately starts the boss theme ($2D).
    txa
    pha
    tya
    pha
    lda #snd_song_boss
    jsr call_bank8_play_song
    pla
    tay
    pla
    tax
@load_entry:
    lda revg_page_groups+1,y
    sta oz_sch_pat,x
    sty oz_t2
    tay
    lda revg_pat_start,y
    sta oz_sch_rec,x
    clc
    adc revg_pat_count,y
    sta oz_sch_end,x
    ldy oz_t2
    lda revg_page_groups+2,y
    sta oz_sch_once,x
    lda #0
    sta oz_cd_idx,x
    lda #1
    sta oz_sch_wait,x
@skip_entry:
    iny
    iny
    iny
    dec oz_t3
    bne @entry
@done:
    rts

; One placed enemy a frame: it comes in when the camera is within 64 px of it.
oz_place_fixed:
    ldy oz_fix_next
    iny
    cpy #revg_fix_count
    bcc :+
    ldy #0
:
    sty oz_fix_next
    ; Used already?
    tya
    and #7
    tax
    lda oz_bits,x
    sta oz_t0
    tya
    lsr a
    lsr a
    lsr a
    tax
    lda oz_fix_used,x
    and oz_t0
    bne @done
    ; X - camera X in -64 .. 319?
    lda revg_fix_x_lo,y
    sec
    sbc camera_low
    sta oz_t1
    lda revg_fix_x_hi,y
    sbc camera_high
    sta oz_t2
    jsr oz_in_spawn_window
    bcs @done
    stx oz_t3                   ; mark it used once it is placed
    lda oz_t0
    sta oz_t2
    lda revg_fix_x_lo,y
    sta oz_t0
    lda revg_fix_x_hi,y
    sta oz_t1
    lda oz_t2
    pha
    lda oz_t3
    pha
    lda revg_fix_y_lo,y
    sta oz_t2
    lda revg_fix_y_hi,y
    sta oz_t3
    lda revg_fix_kind,y
    pha
    lda revg_fix_var,y
    tay
    pla
    jsr oz_spawn
    pla
    tay
    pla
    bcs @done
    ora oz_fix_used,y
    sta oz_fix_used,y
@done:
    jsr oz_place_supports
    rts

oz_bits: .byte 1, 2, 4, 8, 16, 32, 64, 128

; oz_t1/oz_t2 = X - camera X: C clear when it is -64 to 319 (inside the range the
; objects are kept in, -128 to 383).
oz_in_spawn_window:
    lda oz_t1
    clc
    adc #64
    sta oz_t1
    lda oz_t2
    adc #0
    beq @in
    cmp #1
    bne @out
    lda oz_t1
    cmp #128
    rts
@in:
    clc
    rts
@out:
    sec
    rts

; Check one touch trigger / bonus disc per frame (round-robin, like oz_place_fixed).
oz_place_supports:
    ldy oz_sup_next
    iny
    cpy #revg_sup_count
    bcc :+
    ldy #0
:
    sty oz_sup_next
    tya
    and #7
    tax
    lda oz_bits,x
    sta oz_t0
    tya
    lsr a
    lsr a
    lsr a
    tax
    lda oz_sup_used,x
    and oz_t0
    bne @done
    lda revg_sup_x_lo,y
    sec
    sbc camera_low
    sta oz_t1
    lda revg_sup_x_hi,y
    sbc camera_high
    sta oz_t2
    jsr oz_in_spawn_window
    bcs @done
    stx oz_t3
    lda oz_t0
    pha
    lda revg_sup_x_lo,y
    sta oz_t0
    lda revg_sup_x_hi,y
    sta oz_t1
    lda revg_sup_y_lo,y
    sta oz_t2
    lda oz_t3
    pha
    lda #0
    sta oz_t3
    lda revg_sup_var,y
    tay
    lda #ok_trigger
    cpy #2
    bcc :+
    lda #ok_disc
:
    jsr oz_spawn
    pla
    tay
    pla
    bcs @done
    ora oz_sup_used,y
    sta oz_sup_used,y
    lda #0
    sta ob_carry,x
@done:
    rts

; Each scheduler counts down its wait while its type has room, then puts the next record.
oz_run_schedulers:
    ldx #3
@sched:
    stx oz_obj
    lda oz_sch_pat,x
    bmi @next
    lda revg_sched_kind,x
    jsr oz_count_kind
    ldx oz_obj
    tya
    cmp oz_sch_limit,x
    bcs @next
    dec oz_sch_wait,x
    bne @next
    jsr oz_sched_spawn
@next:
    ldx oz_obj
    dex
    bpl @sched
    rts

; Put scheduler X's record: the zombie at camera X + 128 + X ($EBF1), the flags' bit 0
; clear adds the camera to the others.
oz_sched_spawn:
    ldy oz_sch_rec,x
    lda revg_rec_wait,y
    sta oz_sch_wait,x
    lda revg_rec_x_lo,y
    sta oz_t0
    lda revg_rec_x_hi,y
    sta oz_t1
    lda revg_rec_y_lo,y
    sta oz_t2
    lda revg_rec_y_hi,y
    sta oz_t3
    lda revg_sched_kind,x
    cmp #ok_zombie
    bne @not_zombie
    lda oz_t0
    clc
    adc #128
    sta oz_t0
    lda oz_t1
    adc #0
    sta oz_t1
    jsr @add_camera_x
    lda oz_py                   ; from the player's height, then down to the ground
    sta oz_t2
    lda oz_py+1
    sta oz_t3
    jmp @put
@not_zombie:
    lda oz_sch_once,x
    and #1
    beq @add_cam
    ; World-coordinate spawns (e.g. Stage 1 second-half forest ghosts on pages 9-11):
    ; hold the record until the camera is close enough that oz_range_check keeps it alive
    ; (X - camera X < 320). The unicorn boss is exempt from oz_range_check.
    lda revg_sched_kind,x
    cmp #ok_unicorn
    beq @put
    lda oz_t0
    sec
    sbc camera_low
    tay
    lda oz_t1
    sbc camera_high
    bmi @put                    ; behind or at camera
    beq @put                    ; 0..255 px ahead
    cmp #1
    bne @hold_world
    cpy #64                     ; < 320 px ahead?
    bcc @put
@hold_world:
    lda #8
    sta oz_sch_wait,x
    rts
@add_cam:
    jsr @add_camera_x
@put:
    ; The record's variant, then the next record; once-only (flags bit 1) ends,
    ; repeating patterns wrap to the start of the page's pattern.
    ldy oz_sch_rec,x
    lda revg_rec_var,y
    pha
    inc oz_sch_rec,x
    lda oz_sch_rec,x
    cmp oz_sch_end,x
    bcc :+
    lda oz_sch_once,x
    and #2
    bne @end_pat
    ; Arcade $EC36-$EC5B: pause for the type's inter-wave cooldown (bank4:$5DED)
    ; before wrapping back to the start of the page's spawn pattern.
    ldy oz_sch_pat,x
    lda revg_pat_start,y
    sta oz_sch_rec,x
    lda oz_cd_base,x
    clc
    adc oz_cd_idx,x
    tay
    lda oz_cd_table,y
    sta oz_sch_wait,x
    inc oz_cd_idx,x
    lda oz_cd_idx,x
    cmp #7
    bcc :+
    lda #0
    sta oz_cd_idx,x
    jmp :+
@end_pat:
    lda #$ff
    sta oz_sch_pat,x
:
    pla
    tay
    lda revg_sched_kind,x
    jmp oz_spawn
@add_camera_x:
    lda oz_t0
    clc
    adc camera_low
    sta oz_t0
    lda oz_t1
    adc camera_high
    sta oz_t1
    rts

; --- Hits --------------------------------------------------------------------------------
; Shot ap_loop_idx against the objects (called from ap_update_shots). C set when the shot
; is spent. The axe passes through (the arcade's weapon 2).
ap_shot_check_enemies:
    ldx ap_loop_idx
    lda ps_x_lo,x
    sta oz_dx
    lda ps_x_hi,x
    sta oz_dx+1
    lda #254
    sec
    sbc ps_y,x
    sta oz_dy
    lda #0
    sbc ps_y_hi,x
    sta oz_dy+1
    ldx #0
@obj:
    lda ob_flags,x
    and #ofl_shootable
    beq @next
    lda ob_flash,x
    bne @next
    ; dX = object X - shot X
    ldy ob_kind,x
    lda ob_xl,x
    sec
    sbc oz_dx
    sta oz_t0
    lda ob_xh,x
    sbc oz_dx+1
    sta oz_t1
    lda oz_t0
    clc
    adc ok_sx,y
    sta oz_t0
    lda oz_t1
    adc #0
    bne @next
    lda ok_sx,y
    asl a
    cmp oz_t0
    bcc @next
    ; dY = object Y - shot Y within ok_sylo..ok_syhi
    lda ob_yl,x
    sec
    sbc oz_dy
    sta oz_t0
    lda ob_yh,x
    sbc oz_dy+1
    sta oz_t1
    lda oz_t0
    sec
    sbc ok_sylo,y
    sta oz_t0
    lda oz_t1
    sbc #$ff
    bne @next
    lda ok_syhi,y
    sec
    sbc ok_sylo,y
    cmp oz_t0
    bcc @next
    jsr ap_enemy_in_shot_view
    bcc @next
    jmp oz_shot_hit
@next:
    inx
    cpx #ob_max
    bne @obj
    clc
    rts

; Shot ap_loop_idx hit object X.
oz_shot_hit:
    stx oz_obj
    lda ob_flags,x
    bpl @not_shield
    ; The knight's shield: the shot bounces off as a spark.
    ldx ap_loop_idx
    lda ps_x_lo,x
    sta oz_t0
    lda ps_x_hi,x
    sta oz_t1
    lda oz_dy
    sta oz_t2
    lda oz_dy+1
    sta oz_t3
    lda #ok_spark
    ldy #0
    jsr oz_spawn
    bcs :+
    lda #<rf_9C4B
    ldy #>rf_9C4B
    jsr ob_anim
    lda #18
    sta ob_t0,x
    lda #0
    sta ob_carry,x
:
    lda #snd_se_clank
    jsr call_bank8_play_se
    sec
    rts
@not_shield:
    ldx oz_obj
    lda #6
    sta ob_flash,x
    lda ob_kind,x
    cmp #ok_arremer
    bne :+
    lda ob_state,x              ; a sleeping Red Arremer wakes, the hit not counted
    bne :+
    lda #1
    sta ob_state,x
    lda #16
    sta ob_t0,x
    jmp @spent
:
    lda ob_hp,x
    beq @dies
    dec ob_hp,x
    lda #snd_se_hit
    jsr call_bank8_play_se
    jmp @spent
@dies:
    jsr oz_kill
@spent:
    ldx ap_loop_idx
    lda ps_kind,x
    cmp #ap_weapon_axe
    beq :+
    sec
    rts
:
    clc
    rts

; Object X is destroyed: points, then the explosion (and a pot's item at its end).
oz_kill:
    lda #snd_se_kill
    jsr call_bank8_play_se
    ldy ob_kind,x
    lda ok_points,y
    beq :+
    stx oz_obj
    jsr ap_add_score
    ldx oz_obj
:
    ldy ob_kind,x
    lda #<rf_5C54               ; small explosion, 18 frames ($E7A3)
    sta oz_t2
    lda #>rf_5C54
    sta oz_t3
    lda #18
    cpy #ok_zombie
    beq @set
    cpy #ok_crow
    beq @set
    lda #<rf_5CDE               ; the unicorn's
    sta oz_t2
    lda #>rf_5CDE
    sta oz_t3
    lda #21
    cpy #ok_unicorn
    beq @set
    lda #<rf_5CA0               ; large, 36 frames ($E7CE)
    sta oz_t2
    lda #>rf_5CA0
    sta oz_t3
    lda #36
@set:
    sta ob_t0,x
    lda #0
    sta ob_aux,x                ; the score picture to show after (0 none)
    cpy #ok_arremer
    bne :+
    lda #1
    sta ob_aux,x
:
    cpy #ok_magician            ; arcade Magician shows 2000-pt popup (rf_E87C)
    bne :+
    lda #2
    sta ob_aux,x
:
    cpy #ok_unicorn
    bne :+
    lda #2
    sta ob_aux,x
    lda #1
    sta oz_key_timer            ; the key comes after the boss
    ; Arcade $E796: stop the boss BGM ($3F) immediately when the last boss dies.
    txa
    pha
    tya
    pha
    lda #snd_song_none
    jsr call_bank8_play_song
    pla
    tay
    pla
    tax
:
    lda oz_kind_cnt,y
    sec
    sbc #1
    sta oz_kind_cnt,y
    inc oz_kind_cnt + ok_boom
    lda #ok_boom
    sta ob_kind,x
    lda #0
    sta ob_flags,x
    sta ob_flash,x
    sta ob_mirror,x
    jsr ob_stop
    lda oz_t2
    ldy oz_t3
    jmp ob_anim

; Enemies and their shots against the player.
oz_player_contact:
    lda ap_invuln
    ora opt_invincible
    beq :+
    rts
:
    lda ap_state
    cmp #ap_state_knockback
    bcc :+
    rts
:
    ldx #0
@obj:
    lda ob_flags,x
    and #ofl_harmful
    bne :+
    jmp @next
:
    ; Check horizontal overlap first (full 16-bit sbc, then 16-bit +ok_px).
    ldy ob_kind,x
    lda player_x
    sec
    sbc ob_xl,x
    sta oz_t0
    lda player_x+1
    sbc ob_xh,x
    sta oz_t1
    lda oz_t0
    clc
    adc ok_px,y
    sta oz_t0
    lda oz_t1
    adc #0
    beq :+
    jmp @next
:
    lda ok_px,y
    asl a
    cmp oz_t0
    bcs :+
    jmp @next
:
    stx oz_obj
    ; pylo <= dY <= pyhi (6 px less above a crouching player)
    lda ob_yl,x
    sec
    sbc oz_py
    sta oz_dy
    lda ob_yh,x
    sbc oz_py+1
    sta oz_dy+1
    lda ok_pyhi,y
    sta oz_t1
    lda ap_crouch
    beq :+
    lda oz_t1
    sec
    sbc #6
    sta oz_t1
:
    lda oz_dy
    sec
    sbc ok_pylo,y
    sta oz_t0
    lda oz_dy+1
    sbc #$ff
    bne @next_rest
    lda oz_t1
    sec
    sbc ok_pylo,y
    cmp oz_t0
    bcc @next_rest
    ; Hit.
    lda ob_xl,x
    sta ap_probe_x
    lda ob_xh,x
    sta ap_probe_x+1
    lda ob_kind,x
    cmp #ok_shot
    bne @dmg_player
    lda ob_var,x
    beq @shot_dmg               ; ob_var == 0: normal shot; ob_var == 1: Magician frog spell
    jsr ob_free
    lda #<360
    sta ap_frog_timer
    lda #>360
    sta ap_frog_timer+1
    lda #0
    sta ap_crouch
    sta ap_shoot_lock
    inc campaign_hud_dirty      ; blank HUD weapon slot while transformed
    lda #snd_se_rise
    jmp call_bank8_play_se
@shot_dmg:
    jsr ob_free                 ; a shot is used up
@dmg_player:
    jmp ap_apply_player_damage
@next_rest:
    ldx oz_obj
@next:
    inx
    cpx #ob_max
    beq @done
    jmp @obj
@done:
    rts

; --- Items -------------------------------------------------------------------------------
; Item frames by arcade item kind (bank4:$5AD1): 0 armour, 1 torch, 2 lance, 3 axe,
; 4 cross, 5 dagger, 6 the section 0 bonus (200), 19 the 10,000 point bonus.
oz_item_anim_lo: .byte <rf_5B0C, <rf_5B12, <rf_5B20, <rf_5B32, <rf_5B40, <rf_5B4E, <rf_5B5C
oz_item_anim_hi: .byte >rf_5B0C, >rf_5B12, >rf_5B20, >rf_5B32, >rf_5B40, >rf_5B4E, >rf_5B5C
; The FC weapon for arcade kinds 1-5.
oz_item_weapon: .byte 0, ap_weapon_torch, ap_weapon_lance, ap_weapon_axe, ap_weapon_shield, ap_weapon_dagger
; Loop 1 Stage 1 drops only torch, lance, axe, dagger (no Cross / shield until Loop 2).
oz_loop1_weapons: .byte 1, 2, 3, 5

; The pot's item ($EB34): selections 2 and 6 of 0-6 are a weapon other than the one held,
; the rest the bonus.
oz_pick_drop:
    ldy oz_drop_sel
    iny
    cpy #7
    bcc :+
    ldy #0
:
    sty oz_drop_sel
    cpy #2
    beq @weapon
    cpy #6
    beq @weapon
    lda #6
    rts
@weapon:
    lda ap_loop
    bne @weapon_loop2
    jsr oz_random
    and #3
    sta oz_t1
    tay
    lda oz_loop1_weapons,y
    tay
    lda oz_item_weapon,y
    cmp ap_weapon
    bne @ret_y
    lda oz_t1
    clc
    adc #1
    and #3
    tay
    lda oz_loop1_weapons,y
    rts
@ret_y:
    tya
    rts
@weapon_loop2:
    jsr oz_random
    and #3
    clc
    adc #1                      ; 1-4 (includes Cross), then skip the weapon held
    sta oz_t0
    tay
    lda oz_item_weapon,y
    cmp ap_weapon
    bne :+
    lda #5
    sta oz_t0
:
    lda oz_t0
    rts

; Spawn item kind A at object X's place, falling.
oz_drop_item:
    pha
    lda ob_xl,x
    sta oz_t0
    lda ob_xh,x
    sta oz_t1
    lda ob_yl,x
    sta oz_t2
    lda ob_yh,x
    sta oz_t3
    pla
    tay
    lda #ok_item
    jsr oz_spawn
    bcs :+
    lda #0
    sta ob_carry,x
    jsr oz_item_set_anim
    clc
:
    rts

oz_item_set_anim:
    ldy ob_var,x
    cpy #19
    bne :+
    lda #<rf_5C12
    ldy #>rf_5C12
    jmp ob_anim
:
    cpy #7
    bcc :+
    ldy #6
:
    lda oz_item_anim_lo,y
    pha
    lda oz_item_anim_hi,y
    tay
    pla
    jmp ob_anim

oz_item:
    lda ob_state,x
    bne @landed
    jsr oz_fall
    bcc @out
    inc ob_state,x
    lda ob_yl,x
    sec
    sbc #8                      ; sit flush on floor so Arthur can jump over unwanted drops
    sta ob_yl,x
@out:
    rts
@landed:
    jsr oz_rel_player
    jsr oz_abs_d
    cmp #13
    bcs @out
    cpy #12
    bcs @out
    ; Taken.
    jsr ob_free
    ldy ob_var,x
    bne @not_armour
    lda #ap_armor_full
    sta ap_armor
    lda #snd_se_pickup
    jmp call_bank8_play_se
@not_armour:
    cpy #6
    bcs @bonus
    lda oz_item_weapon,y
    sta ap_weapon
    inc campaign_hud_dirty
    lda #snd_se_pickup
    jmp call_bank8_play_se
@bonus:
    lda #snd_se_pickup
    jsr call_bank8_play_se
    lda #2                      ; 200
    cpy #19
    bne :+
    lda #100                    ; 10,000
:
    jmp ap_add_score

; An explosion; then a score picture or a pot's item.
oz_boom:
    dec ob_t0,x
    bne @out
    lda ob_carry,x
    beq :+
    jsr oz_pick_drop
    pha
    jsr ob_free
    pla
    jmp oz_drop_item
:
    lda ob_aux,x
    beq @free
    dec oz_kind_cnt + ok_boom
    inc oz_kind_cnt + ok_popup
    lda #ok_popup
    sta ob_kind,x
    lda #63
    sta ob_t0,x
    lda ob_aux,x
    cmp #2
    beq :+
    lda #<rf_E878               ; 1000
    ldy #>rf_E878
    jmp ob_anim
:
    lda #<rf_E87C               ; 2000
    ldy #>rf_E87C
    jmp ob_anim
@free:
    jmp ob_free
@out:
    rts

oz_popup:
    dec ob_t0,x
    bne :+
    jmp ob_free
:
    rts

; Discs (support $00 variants 2 and 3): 200 or 500 points on touch (X +-12, Y +-8).
oz_disc:
    lda ob_state,x
    bne oz_popup
    lda ob_t1,x
    bne :+
    inc ob_t1,x
    lda ob_var,x
    cmp #3
    beq @five
    lda #<rf_5840
    ldy #>rf_5840
    jsr ob_anim
    jmp :+
@five:
    lda #<rf_584E
    ldy #>rf_584E
    jsr ob_anim
:
    jsr oz_rel_player
    jsr oz_abs_d
    cmp #13
    bcs @out
    cpy #9
    bcs @out
    inc ob_state,x
    lda #31
    sta ob_t0,x
    lda #snd_se_pickup
    jsr call_bank8_play_se
    lda ob_var,x
    cmp #3
    beq :+
    lda #<rf_E864
    ldy #>rf_E864
    jsr ob_anim
    lda #2
    jmp ap_add_score
:
    lda #<rf_E870
    ldy #>rf_E870
    jsr ob_anim
    lda #5
    jmp ap_add_score
@out:
    rts

; Hidden triggers: variant 0 puts the armour 100 px right when Arthur has lost it,
; variant 1 the 10,000 point bonus 100 px right and 128 px up.
oz_trigger:
    jsr oz_rel_player
    jsr oz_abs_d
    cmp #17
    bcs @out
    cpy #17
    bcs @out
    jsr ob_free
    lda ob_var,x
    bne @bonus
    lda ap_armor
    cmp #ap_armor_full
    beq @out
    lda #0
    jsr oz_drop_item
    bcs @out
    jsr oz_push_right
    lda #snd_se_rise
    jmp call_bank8_play_se
@bonus:
    lda #19
    jsr oz_drop_item
    bcs @out
    lda ob_yl,x
    clc
    adc #128
    sta ob_yl,x
    bcc :+
    inc ob_yh,x
:
    jsr oz_push_right
    lda #snd_se_rise
    jmp call_bank8_play_se
@out:
    rts

oz_push_right:
    lda ob_xl,x
    clc
    adc #100
    sta ob_xl,x
    bcc :+
    inc ob_xh,x
:
    rts

; Arcade $72CC-$7478: after the unicorn dies, wait until player X >= cam_max - 48 (3280),
; then spawn the key at (cam_max + 37 = 3365, Y = $00B0 = 176) with fanfare $3E and the
; 30-frame sparkle animation rf_7422, then descend at constant -1.24 px/F ($FE.C3) as rf_7430.
revg_key_trigger_x = 3328 - 48  ; $0CD0
revg_key_spawn_x   = 3328 + 37  ; $0D25 (3365)
revg_key_spawn_y   = $B0        ; 176 (arcade $7416 for section 0)

oz_key_wait:
    lda oz_key_timer
    beq @done
    cmp #24                     ; wait 21F boss explosion + 3F before checking player X
    bcs @check_pos
    inc oz_key_timer
    rts
@check_pos:
    ; Arcade $72D8: player X >= camera_X_limit - $30 (3280).
    lda player_x
    cmp #<revg_key_trigger_x
    lda player_x+1
    sbc #>revg_key_trigger_x
    bcc @done
    lda #<revg_key_spawn_x
    sta oz_t0
    lda #>revg_key_spawn_x
    sta oz_t1
    lda #revg_key_spawn_y
    sta oz_t2
    lda #0
    sta oz_t3
    tay
    lda #ok_key
    jsr oz_spawn
    bcs @done                   ; retry next frame if object table is full
    lda #0
    sta oz_key_timer
    sta ob_carry,x
    sta ob_state,x              ; state 0: 30-frame sparkle before descending
    lda #30                     ; arcade $740C: $1E frames
    sta ob_t0,x
    lda #<rf_7422               ; arcade $7411: key appearance sparkle
    ldy #>rf_7422
    jsr ob_anim
    lda #snd_song_key           ; arcade $7409: $3E key appearance fanfare
    jmp call_bank8_play_song
@done:
    rts

oz_key:
    lda ob_state,x
    beq @sparkle
    cmp #1
    beq @falling
    jmp @landed
@sparkle:
    ; Arcade $743B: hold rf_7422 for 30 frames, then switch to rf_7430 and fall at -$01.3D.
    dec ob_t0,x
    bne @out
    inc ob_state,x              ; -> state 1: falling
    lda #$c3                    ; arcade $7479: $FE.$C3 = -1.238 px/F constant descent
    sta ob_vyf,x
    lda #$fe
    sta ob_vyi,x
    lda #<rf_7430
    ldy #>rf_7430
    jmp ob_anim
@falling:
    jsr ob_move
    jsr oz_on_ground
    bcc @out
    jsr oz_snap_ground
    jsr ob_stop
    inc ob_state,x              ; -> state 2: landed
@out:
    rts
@landed:
    ; Arcade $730D-$733E: ground only, |dx| <= 8, |dy| <= 16.
    lda ap_state
    cmp #ap_state_air
    beq @out
    jsr oz_rel_player
    jsr oz_abs_d
    cmp #9
    bcs @out
    cpy #17
    bcs @out
    ; Arcade $7472: key disappears on pickup; clear all objects and shots.
    ldy #ob_max - 1
    lda #0
@clear_others:
    sta ob_kind,y
    sta ob_flags,y
    dey
    bpl @clear_others
    ldy #ok_kinds - 1
@clear_cnts:
    sta oz_kind_cnt,y
    dey
    bpl @clear_cnts
    ldy #ap_max_shots - 1
@clear_shots:
    sta ps_active,y
    dey
    bpl @clear_shots
    ; Arcade $7341: face right, walk 50F -> pause 60F in rf_7374 ($3B) -> walk 70F into gate.
    lda #0
    sta player_left
    sta ap_crouch
    sta ap_shoot_lock
    sta ap_clear_key_y          ; subpixel X accumulator for 1.125 px/F walk ($01.$20)
    lda ap_state
    cmp #ap_state_air
    beq :+
    lda #ap_state_ground
    sta ap_state
:
    lda #1
    sta ap_key_collected
    sta ap_clear_seq
    lda #50                     ; arcade $7345: $32 frames walk to gate
    sta ap_clear_timer
    lda #2                      ; 200 pts on key pickup
    jmp ap_add_score

; --- Enemy shots -------------------------------------------------------------------------
; Spawn a shot at (oz_t0..oz_t3) aimed at the player at about 2.26 px (16 directions),
; animation A/Y. X = the shot.
oz_aimed_shot:
    pha
    tya
    pha
    lda #ok_shot
    ldy #0
    jsr oz_spawn
    pla
    tay
    pla
    bcs @none
    jsr ob_anim
    lda #ofl_harmful
    sta ob_flags,x
    lda #0
    sta ob_carry,x
    jsr oz_aim
    lda #snd_se_efire
    jsr call_bank8_play_se
    clc
@none:
    rts

; Aim object X at the player: 2.26 px split between X and Y by the larger distance.
oz_aim:
    jsr oz_rel_player
    jsr oz_abs_d
    sta oz_t0                   ; |dx|
    sty oz_t1                   ; |dy|
    ; Speeds: the larger axis 2.26, the other 2.26 * small / large (rounded to 16ths).
    lda oz_t0
    cmp oz_t1
    bcs @x_major
    ; Y major
    lda #$02
    sta ob_vyi,x
    lda #$42
    sta ob_vyf,x
    lda oz_t0
    ldy oz_t1
    jsr oz_ratio16
    sta ob_vxf,x
    lda #0
    sta ob_vxi,x
    jmp @signs
@x_major:
    lda #$02
    sta ob_vxi,x
    lda #$42
    sta ob_vxf,x
    lda oz_t1
    ldy oz_t0
    jsr oz_ratio16
    sta ob_vyf,x
    lda #0
    sta ob_vyi,x
@signs:
    ; Toward the player: X sign of oz_dx, Y opposite to oz_dy.
    lda oz_dx+1
    bpl :+
    jsr ob_neg_vx
:
    lda oz_dy+1
    bmi :+
    jsr ob_neg_vy
:
    rts

; A = small, Y = large -> A = 2.26 * small / large as a fraction (x256, up to 255).
oz_ratio16:
    sta oz_t2
    sty oz_t3
    ldy #0
    lda oz_t2
    asl a
    asl a                       ; small * 4 (/ large) -> quarters, roughly *2.26/2.26
:
    cmp oz_t3
    bcc :+
    sbc oz_t3
    iny
    cpy #4
    bne :-
:
    tya
    asl a
    asl a
    asl a
    asl a
    asl a
    asl a                       ; quarters -> 64ths of 256 (0, 64, 128, 192, 255)
    bcc :+
    lda #$ff
:
    ora #$20
    rts

ob_neg_vx:
    lda #0
    sec
    sbc ob_vxf,x
    sta ob_vxf,x
    lda #0
    sbc ob_vxi,x
    sta ob_vxi,x
    rts

ob_neg_vy:
    lda #0
    sec
    sbc ob_vyf,x
    sta ob_vyf,x
    lda #0
    sbc ob_vyi,x
    sta ob_vyi,x
    rts

; Shots fly straight and go when they leave the screen.
oz_shot:
    jsr ob_move
    lda ob_xl,x
    sec
    sbc camera_low
    lda ob_xh,x
    sbc camera_high
    bne @gone
    lda ob_yh,x
    bne @gone
    lda ob_yl,x
    cmp #240
    bcs @gone
    rts
@gone:
    jmp ob_free

; --- Zombie (type $0B) ---------------------------------------------------------------------
; States: 0 coming down to the ground, 1 rising (87 frames), 2 walking, 3 sinking (36).
oz_zombie:
    lda ob_state,x
    bne @not_down
    ; Arcade $D25A: scan straight down from player height to solid/oneway ground
    ; (skipping ladders/air), completing immediately so zombies never drift into view
    ; midair or pop into existence standing inside the screen while Arthur walks.
@scan_ground:
    jsr oz_on_ground
    bcs @grounded
    lda ob_yl,x
    sec
    sbc #8
    sta ob_yl,x
    bcs @scan_ground
    dec ob_yh,x
    lda ob_yh,x
    bpl @scan_ground
    jmp ob_free                 ; no ground below (e.g. pit): discard
@grounded:
    jsr oz_snap_ground
    jsr oz_face_player
    ; Variant 1 walks straight in only when spawning off-screen; if on-screen, rise from ground.
    lda ob_var,x
    beq @rise
    lda ob_xl,x
    sec
    sbc camera_low
    sta oz_t0
    lda ob_xh,x
    sbc camera_high
    bne @walk_in                ; off-screen left (<0) or right (>=256)
    lda oz_t0
    cmp #248
    bcs @walk_in                ; at right edge
    jmp @rise                   ; inside screen: rise out of the ground instead of popping in
@walk_in:
    jmp oz_zombie_walk_start
@rise:
    ; rise1/rise2 are 16px-tall shapes (bottom at origin+7 vs +15 for 32px rise3/walk):
    ; lower arcade Y by 8 px so the dirt mound & emerging zombie sit flush on the ground.
    lda ob_yl,x
    sec
    sbc #8
    sta ob_yl,x
    bcs :+
    dec ob_yh,x
:
    lda #snd_se_rise
    jsr call_bank8_play_se
    lda #1
    sta ob_state,x
    lda #87
    sta ob_t0,x
    lda #<rf_5272
    ldy #>rf_5272
    sta oz_t2
    sty oz_t3
    lda #<rf_523C               ; the $523C series faces right ($526D goes on to the right walk $52FC)
    ldy #>rf_523C
    jmp ob_anim_dir
@not_down:
    cmp #1
    bne @not_rising
    dec ob_t0,x
    lda ob_t0,x
    cmp #17                     ; 70F of 16px frames (rf_523C..rf_5249) done -> 32px rf_524D/rf_5283
    bne :+
    ; Switching from 16px rise (+7) to 32px rise (+15): restore arcade Y by +8 px.
    ; Let rs_anim_step advance naturally through rf_524D (11F) -> rf_5253 (6F) = 17F.
    lda ob_yl,x
    clc
    adc #8
    sta ob_yl,x
    bcc :+
    inc ob_yh,x
:
    lda ob_t0,x
    bne :+
    ; Exact end of rf_5253/rf_5289 (87F total): walk immediately before sink frame rf_5259 plays!
    jmp oz_zombie_walk_start
:
    rts
@not_rising:
    cmp #2
    beq :+
    jmp @sinking
:
    ; Walk at 0.81 px; after passing the player walk on for 40-110 frames, then sink.
    ; Only probe the floor metatile when X crosses a 16-px metatile column boundary.
    lda ob_xl,x
    sta oz_t3
    jsr ob_move
    lda ob_aux,x
    bne @past
    jsr oz_rel_player
    lda ob_dir,x
    beq :+
    lda oz_dx+1                 ; walking left: past when the player is right of it
    bmi @walk_on
    bpl @passed
:
    lda oz_dx+1
    bpl @walk_on
@passed:
    inc ob_aux,x
    jsr oz_random
    and #63
    clc
    adc #40
    sta ob_t0,x
    rts
@walk_on:
    lda rs_frame
    and #1
    bne :+
    dec ob_t1,x                 ; the 180-step walk time ($0A)
    beq @sink
:
    ; The ground ends: sink (only possible when crossing a 16-px metatile column).
    lda ob_xl,x
    eor oz_t3
    and #$f0
    beq @walk_rts
    jsr oz_on_ground
    bcc @sink
@walk_rts:
    rts
@past:
    dec ob_t0,x
    beq @sink
    lda ob_xl,x
    eor oz_t3
    and #$f0
    beq @walk_rts
    jsr oz_on_ground
    bcc @sink
    rts
@sink:
    ; Start sink on 32px rf_5259/rf_528F (6F), then lower Y by 8px for 16px rf_525F..rf_526D (30F).
    lda #3
    sta ob_state,x
    lda #36
    sta ob_t0,x
    lda #0
    sta ob_flags,x
    jsr ob_stop
    lda #<rf_528F
    ldy #>rf_528F
    sta oz_t2
    sty oz_t3
    lda #<rf_5259
    ldy #>rf_5259
    jmp ob_anim_dir
@sinking:
    dec ob_t0,x
    lda ob_t0,x
    cmp #30                     ; 6F of 32px rf_5259/rf_528F done -> 16px rf_525F/rf_5295
    bne :+
    lda ob_yl,x
    sec
    sbc #8
    sta ob_yl,x
    bcs :+
    dec ob_yh,x
:
    lda ob_t0,x
    bne :+
    jmp ob_free
:
    rts

oz_zombie_walk_start:
    lda #2
    sta ob_state,x
    lda #0
    sta ob_aux,x
    lda #180
    sta ob_t1,x
    lda #ofl_shootable | ofl_harmful
    sta ob_flags,x
    lda #$cf                    ; 0.81 px
    ldy #0
    jsr ob_set_vx_dir
    lda #<rf_5316
    ldy #>rf_5316
    sta oz_t2
    sty oz_t3
    lda #<rf_52FC
    ldy #>rf_52FC
    jmp ob_anim_dir

; A/Y = the left animation, oz_t2/oz_t3 = the right one: by ob_dir.
oz_anim_lr:
    pha
    lda ob_dir,x
    bne :+
    pla
    lda oz_t2
    ldy oz_t3
    jmp ob_anim
:
    pla
    jmp ob_anim

; --- Crow (type $01, variant 5) --------------------------------------------------------
; 0 waiting for the screen, 1 sitting (looks at the player, flies off after its time),
; 2 flying 1.25 px with the swing.
oz_crow_sit_time: .byte 80, 180, 125, 160, 60, 10, 110, 165
oz_crow_amp: .byte 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 16, 12, 8, 14, 6, 10

oz_crow:
    lda ob_state,x
    bne @not_wait
    lda #ofl_shootable | ofl_harmful
    sta ob_flags,x
    jsr oz_random
    and #7
    tay
    lda oz_crow_sit_time,y
    sta ob_t0,x
    lda #1
    sta ob_state,x
    jsr oz_face_player
    jmp @pose
@not_wait:
    cmp #1
    beq @far1794
    jmp @flying
@far1794:
    ; Turn to the player; a new pose when turning or every 55-75 frames.
    lda ob_dir,x
    pha
    jsr oz_face_player
    pla
    cmp ob_dir,x
    bne @pose
    dec ob_t1,x
    bne :+
@pose:
    jsr oz_random
    and #15
    clc
    adc #55
    sta ob_t1,x
    jsr oz_random
    and #1
    beq @pose_a
    lda #<rf_4A0C               ; right (the arcade draws $4A0C mirrored)
    ldy #>rf_4A0C
    sta oz_t2
    sty oz_t3
    lda #<rf_4A4A               ; left
    ldy #>rf_4A4A
    jsr oz_anim_lr
    jmp :+
@pose_a:
    lda #<rf_4A04
    ldy #>rf_4A04
    sta oz_t2
    sty oz_t3
    lda #<rf_4A42
    ldy #>rf_4A42
    jsr oz_anim_lr
:
    ; Arcade $A450: only count sit timer while on screen
    lda ob_xl,x
    sec
    sbc camera_low
    lda ob_xh,x
    sbc camera_high
    bne @out
    dec ob_t0,x
    bne @out
    ; Fly off the way it faces.
    lda #2
    sta ob_state,x
    lda ob_yl,x
    sta ob_by_l,x
    lda ob_yh,x
    sta ob_by_h,x
    lda #16
    sta ob_aux2,x
    lda #0
    sta ob_aux,x
    lda #$40
    ldy #1
    jsr ob_set_vx_dir
    lda #<rf_4A2E
    ldy #>rf_4A2E
    sta oz_t2
    sty oz_t3
    lda #<rf_4A6C
    ldy #>rf_4A6C
    jmp oz_anim_lr
@out:
    rts
@flying:
    jsr ob_move
    ; Y = base + amplitude * sin; update amplitude on every half-period (bit 7 flip, ~21F).
    lda ob_aux,x
    clc
    adc #6
    sta oz_t0
    eor ob_aux,x
    php
    lda oz_t0
    sta ob_aux,x
    plp
    bpl :+
    jsr oz_random
    and #15
    tay
    lda oz_crow_amp,y
    sta ob_aux2,x
:
    lda ob_aux,x
    ldy ob_aux2,x
    jsr oz_swing
    jmp oz_set_y_from_base

; ob_y = base + oz_mul.
oz_set_y_from_base:
    lda ob_by_l,x
    clc
    adc oz_mul
    sta ob_yl,x
    lda ob_by_h,x
    adc oz_mul+1
    sta ob_yh,x
    rts

; --- Man-eating plant (type $11) ------------------------------------------------------
oz_plant_waits: .byte 65, 70, 8, 80, 8, 55, 60, 85, 80, 90, 33, 73, 75, 90, 45, 9, 79, 29, 80, 45, 53

oz_plant:
    lda ob_state,x
    bne @not_init
    lda #ofl_shootable | ofl_harmful
    sta ob_flags,x
    lda #1
    sta ob_state,x
    lda oz_plant_waits
    sta ob_t0,x
    lda #0
    sta ob_aux,x
@idle_anim:
    jsr oz_face_player
    lda #<rf_56E5
    ldy #>rf_56E5
    sta oz_t2
    sty oz_t3
    lda #<rf_56D7
    ldy #>rf_56D7
    jmp oz_anim_lr
@not_init:
    cmp #1
    bne @opening
    ; Count while on screen.
    lda ob_xl,x
    sec
    sbc camera_low
    lda ob_xh,x
    sbc camera_high
    bne @out
    lda ob_dir,x
    pha
    jsr oz_face_player
    pla
    cmp ob_dir,x
    beq :+
    jsr @idle_anim
:
    dec ob_t0,x
    bne @out
    lda #2
    sta ob_state,x
    lda #24
    sta ob_t0,x
    lda #<rf_5709
    ldy #>rf_5709
    sta oz_t2
    sty oz_t3
    lda #<rf_56F7
    ldy #>rf_56F7
    jmp oz_anim_lr
@out:
    rts
@opening:
    dec ob_t0,x
    bne @out
    ; Shoot (type 6) at (X - 1, Y + 5) and read the next wait.
    lda ob_xl,x
    sec
    sbc #1
    sta oz_t0
    lda ob_xh,x
    sbc #0
    sta oz_t1
    lda ob_yl,x
    clc
    adc #5
    sta oz_t2
    lda ob_yh,x
    adc #0
    sta oz_t3
    stx oz_obj
    lda #<rf_FD7C
    ldy #>rf_FD7C
    jsr oz_aimed_shot
    ldx oz_obj
    inc ob_aux,x
    ldy ob_aux,x
    cpy #21
    bcc :+
    ldy #0
    tya
    sta ob_aux,x
:
    lda oz_plant_waits,y
    sta ob_t0,x
    lda #1
    sta ob_state,x
    jmp @idle_anim

; --- Woody Pig / Forest Ghost (type $00, arcade $9F41) ----------------------------------
; Follows docs/revision-g-enemy-behaviour.md (difficulty row 0):
;   state 0: init ($0000) -> invulnerable, pick loop count (0-7), speed (1.55 or 2.25)
;   state 1: variant 0 off-screen fast entry ($0001: 2x move until screen X in 16..240)
;   state 2: variant 1 tree-trunk glowing eyes ($0002: 48 frames of rf_475A/rf_4764)
;   state 3: horizontal flight ($0100: every 16F check $A07D loop acc & $A1F9 shoot)
;   state 4: 180-deg circular loop ($0101: 8 steps of 16-dir circle, 31F or 50F; extra
;            180-deg turn if heading toward far half of screen)
;   state 5: shoot aim wait ($0102.1: 26F stopped, facing player)
;   state 6: shoot pose ($0102.2: 10F rf_4992/rf_49A0, then fires strictly H or V 2.27 px)
;   state 7: shoot recovery ($0102.3: 10F, then resumes state 3)
; Fields: ob_by_l (bit 0: fast 2.25 px, bit 1: 50F slow loop, bit 7: extra turn done),
;   ob_by_h (loops left 0-7), ob_aux (16-dir angle 0..15: 0=R, 4=U, 8=L, 12=D),
;   ob_aux2 ($A07D loop accumulator), ob_t0 (state timer), ob_t1 (16F tick),
;   ob_t2 (loop delta +1 CCW / $FF CW), ob_step (loop steps left 8..1).
oz_pig_cos_f:
    .byte $8d, $6f, $19, $98, $00, $68, $e7, $91, $73, $91, $e7, $68, $00, $98, $19, $6f
oz_pig_cos_i:
    .byte $01, $01, $01, $00, $00, $ff, $fe, $fe, $fe, $fe, $fe, $ff, $00, $00, $01, $01
oz_pig_loop_add:
    .byte $4c, $50, $26, $19    ; $A07D: |dx| 0-31, 32-63, 64-95, 96-127

oz_pig_set_vel:
    lda ob_aux,x
    and #$0f
    sta ob_aux,x
    tay
    ; Fast horizontal speed (2.25 px = $0240) when ob_by_l bit 0 is set and angle is 0 or 8.
    lda ob_by_l,x
    and #1
    beq @norm_vx
    cpy #0
    bne @chk_fast_l
    lda #$40
    sta ob_vxf,x
    lda #$02
    sta ob_vxi,x
    jmp @set_vy
@chk_fast_l:
    cpy #8
    bne @norm_vx
    lda #$c0
    sta ob_vxf,x
    lda #$fd
    sta ob_vxi,x
    jmp @set_vy
@norm_vx:
    lda oz_pig_cos_f,y
    sta ob_vxf,x
    lda oz_pig_cos_i,y
    sta ob_vxi,x
@set_vy:
    tya
    sec
    sbc #4
    and #$0f
    tay
    lda oz_pig_cos_f,y
    sta ob_vyf,x
    lda oz_pig_cos_i,y
    sta ob_vyi,x
    rts

oz_pig_fly_anim:
    lda #<rf_4974
    ldy #>rf_4974
    sta oz_t2
    sty oz_t3
    lda #<rf_4966
    ldy #>rf_4966
    jmp oz_anim_lr

oz_pig_enter_fly:
    lda #3
    sta ob_state,x
    lda #ofl_shootable | ofl_harmful
    sta ob_flags,x
    lda #0
    ldy ob_dir,x
    beq :+
    lda #8
:
    sta ob_aux,x
    jsr oz_pig_set_vel
    jmp oz_pig_fly_anim

oz_pig_loop_step_time:
    lda ob_by_l,x
    and #2
    beq :+
    lda #6                      ; 50-frame loop
    rts
:
    lda #4                      ; 31-frame loop
    rts

oz_pig:
    lda ob_state,x
    beq @init
    cmp #1
    bne :+
    jmp @entry_v0
:
    cmp #2
    bne :+
    jmp @entry_v1
:
    cmp #3
    bne :+
    jmp @flying
:
    cmp #4
    bne :+
    jmp @looping
:
    jmp @shooting

@init:
    lda #0
    sta ob_flags,x              ; invulnerable while emerging ($0000)
    sta ob_aux2,x
    sta ob_t1,x
    jsr oz_face_player
    jsr oz_random
    and #7
    sta ob_by_h,x               ; loops remaining (0-7)
    jsr oz_random
    and #3
    bne :+
    lda #1                      ; 1 in 4 uses fast 2.25 px horizontal speed
    bne @set_spd
:
    lda #0
@set_spd:
    sta oz_t0
    jsr oz_random
    and #2                      ; bit 1: 50F (6F/step) vs 31F (4F/step) loop
    ora oz_t0
    sta ob_by_l,x
    lda #0
    ldy ob_dir,x
    beq :+
    lda #8
:
    sta ob_aux,x
    lda ob_var,x
    bne @start_v1
    ; Variant 0 ($0001): fly in at 2x speed until on-screen (screen X in 16..240).
    lda #1
    sta ob_state,x
    jsr oz_pig_set_vel
    jmp oz_pig_fly_anim
@start_v1:
    ; Variant 1 ($0002): glowing red eyes in the tree trunk for 48 frames.
    lda #2
    sta ob_state,x
    lda #48
    sta ob_t0,x
    jsr ob_stop
    lda #<rf_4764
    ldy #>rf_4764
    sta oz_t2
    sty oz_t3
    lda #<rf_475A
    ldy #>rf_475A
    jmp oz_anim_lr

@entry_v0:
    jsr ob_move
    jsr ob_move                 ; moves twice a frame while outside screen X 16..240
    lda ob_xl,x
    sec
    sbc camera_low
    tay
    lda ob_xh,x
    sbc camera_high
    bne @out_early
    cpy #16
    bcc @out_early
    cpy #241
    bcs @out_early
    jmp @emerge
@out_early:
    rts

@entry_v1:
    dec ob_t0,x
    bne @out_early
    jsr oz_face_player
@emerge:
    lda #snd_se_ghost
    jsr call_bank8_play_se
    jmp oz_pig_enter_fly

@flying:
    jsr ob_move
    inc ob_t1,x
    lda ob_t1,x
    and #15
    bne @out_early
    jsr oz_rel_player
    jsr oz_abs_d
    sta oz_t0                   ; |dx|
    ; 1) $A07D loop check: accumulate by |dx| bucket (0-31, 32-63, 64-95, 96-127).
    lda ob_by_h,x
    beq @chk_shoot
    lda oz_t0
    cmp #128
    bcs @chk_shoot
    lsr a
    lsr a
    lsr a
    lsr a
    lsr a                       ; 0..3
    tay
    lda ob_aux2,x
    clc
    adc oz_pig_loop_add,y
    sta ob_aux2,x
    bcc @chk_shoot
    ; Start 180-degree circular loop ($0101)!
    dec ob_by_h,x
    lda ob_by_l,x
    and #$7f                    ; clear extra-turn flag
    sta ob_by_l,x
    ; Choose dive (down) vs climb (up) from oz_dy = ghost Y - player Y:
    ;   32..64 px above -> dive down; < 32 px above (or below) -> loop up;
    ;   > 64 px above -> ~85% dive down, ~15% loop up.
    lda oz_dy+1
    bmi @want_up
    bne @high_above
    lda oz_dy
    cmp #32
    bcc @want_up
    cmp #65
    bcc @want_down
@high_above:
    jsr oz_random
    cmp #38                     ; ~15%
    bcc @want_up
@want_down:
    ; Going right (dir=0): down is CW (-1, angle 0->15->12->8). Going left (dir=1): down is CCW (+1, angle 8->9->12->0).
    lda #$ff
    ldy ob_dir,x
    beq @set_turn
    lda #$01
    bne @set_turn
@want_up:
    ; Going right (dir=0): up is CCW (+1, angle 0->1->4->8). Going left (dir=1): up is CW (-1, angle 8->7->4->0).
    lda #$01
    ldy ob_dir,x
    beq @set_turn
    lda #$ff
@set_turn:
    sta ob_t2,x
    lda #4
    sta ob_state,x
    lda #8
    sta ob_step,x
    jsr oz_pig_loop_step_time
    sta ob_t0,x
    rts

@chk_shoot:
    ; 2) $A1F9 shoot check: on-screen, |dx| > 16, above player (oz_dy >= 0), enemy shots < 1.
    lda ob_xl,x
    sec
    sbc camera_low
    lda ob_xh,x
    sbc camera_high
    bne @out_fly                ; do not stop off-screen to shoot
    lda oz_t0
    cmp #17
    bcc @out_fly
    lda oz_dy+1
    bmi @out_fly
    lda #ok_shot
    jsr oz_count_kind
    ldx oz_obj
    cpy #1
    bcs @out_fly
    lda #5
    sta ob_state,x
    lda #26                     ; $A19E[0]: 26 frames wait before shoot pose
    sta ob_t0,x
    jsr ob_stop
    jsr oz_face_player
    jmp oz_pig_fly_anim
@out_fly:
    rts

@looping:
    jsr ob_move
    dec ob_t0,x
    bne @out_fly
    lda ob_aux,x
    clc
    adc ob_t2,x
    and #$0f
    sta ob_aux,x
    jsr oz_pig_set_vel
    ; Update facing sprite when crossing vertical (angle 4 or 12).
    lda ob_aux,x
    cmp #5
    bcc @face_r
    cmp #13
    bcs @face_r
    lda #1
    bne @upd_face
@face_r:
    lda #0
@upd_face:
    cmp ob_dir,x
    beq :+
    sta ob_dir,x
    jsr oz_pig_fly_anim
:
    dec ob_step,x
    beq @loop_half_done
    jsr oz_pig_loop_step_time
    sta ob_t0,x
    rts
@loop_half_done:
    ; If heading away from screen center (toward far half), do one more 180-deg turn (360-deg loop).
    lda ob_by_l,x
    bmi @loop_finish
    lda ob_xl,x
    sec
    sbc camera_low
    tay
    lda ob_xh,x
    sbc camera_high
    bne @loop_finish
    ; Left half (screen X < 128) & heading left (dir=1), or right half (>= 128) & heading right (dir=0):
    cpy #128
    bcs @right_half
    lda ob_dir,x
    beq @loop_finish
    bne @loop_again
@right_half:
    lda ob_dir,x
    bne @loop_finish
@loop_again:
    lda ob_by_l,x
    ora #$80
    sta ob_by_l,x
    lda #8
    sta ob_step,x
    jsr oz_pig_loop_step_time
    sta ob_t0,x
    rts
@loop_finish:
    jmp oz_pig_enter_fly

@shooting:
    dec ob_t0,x
    beq :+
    rts
:
    lda ob_state,x
    cmp #5
    bne @chk_fire
    ; $0102.2: switch to shoot pose for 10 frames.
    lda #6
    sta ob_state,x
    lda #10
    sta ob_t0,x
    jsr oz_face_player
    lda #<rf_49A0
    ldy #>rf_49A0
    sta oz_t2
    sty oz_t3
    lda #<rf_4992
    ldy #>rf_4992
    jmp oz_anim_lr
@chk_fire:
    cmp #6
    beq :+
    jmp @shoot_resume
:
    ; $0102.3: fire strictly horizontal or strictly vertical spear at 2.27 px ($0245), wait 10F.
    lda #7
    sta ob_state,x
    lda #10
    sta ob_t0,x
    lda ob_xl,x
    sta oz_t0
    lda ob_xh,x
    sta oz_t1
    lda ob_yl,x
    sta oz_t2
    lda ob_yh,x
    sta oz_t3
    stx oz_obj
    lda #ok_shot
    ldy #0
    jsr oz_spawn
    bcc :+
    jmp @shot_done
:
    lda #ofl_harmful
    sta ob_flags,x
    lda #0
    sta ob_carry,x
    jsr oz_rel_player
    jsr oz_abs_d
    sty oz_t1                   ; |dy|
    cmp oz_t1
    bcc @shot_vert
    ; Horizontal at +-2.27 px ($0245).
    lda #0
    sta ob_vyf,x
    sta ob_vyi,x
    lda oz_dx+1
    bmi @shot_left
    lda #$45
    sta ob_vxf,x
    lda #$02
    sta ob_vxi,x
    lda #0
    sta ob_mirror,x
    lda #<rf_FD12               ; arcade $FD12: Woody Pig spear Right
    ldy #>rf_FD12
    jmp @shot_h_anim
@shot_left:
    lda #$bb
    sta ob_vxf,x
    lda #$fd
    sta ob_vxi,x
    lda #0
    sta ob_mirror,x
    lda #<rf_FD19               ; arcade $FD19: Woody Pig spear Left
    ldy #>rf_FD19
@shot_h_anim:
    jsr ob_anim
    jmp @shot_sfx
@shot_vert:
    ; Vertical at +-2.27 px ($0245): oz_dy >= 0 means player is below (vy negative).
    lda #0
    sta ob_vxf,x
    sta ob_vxi,x
    sta ob_mirror,x
    lda oz_dy+1
    bmi @shot_up
    lda #$bb
    sta ob_vyf,x
    lda #$fd
    sta ob_vyi,x
    lda #<rf_FD27               ; arcade $FD27: Woody Pig spear Down
    ldy #>rf_FD27
    jmp @shot_v_anim
@shot_up:
    lda #$45
    sta ob_vyf,x
    lda #$02
    sta ob_vyi,x
    lda #<rf_FD20               ; arcade $FD20: Woody Pig spear Up
    ldy #>rf_FD20
@shot_v_anim:
    jsr ob_anim
@shot_sfx:
    lda #snd_se_efire
    jsr call_bank8_play_se
@shot_done:
    ldx oz_obj
@out_shoot:
    rts
@shoot_resume:
    jmp oz_pig_enter_fly

; --- Flying knight (type $03) --------------------------------------------------------------
; Left at 1.06 px on a swing of 50 px (86 frames a period); the shield holds while it is
; right of the player.
oz_knight:
    lda ob_state,x
    bne @flying
    lda #1
    sta ob_state,x
    lda ob_yl,x
    sta ob_by_l,x
    lda ob_yh,x
    sta ob_by_h,x
    lda #1
    sta ob_dir,x
    jsr oz_random
    and #$80                    ; random initial up/down arc phase
    sta ob_aux,x
    lda #$10                    ; 1.06 px
    ldy #1
    jsr ob_set_vx_dir
    lda #<rf_AEB5
    ldy #>rf_AEB5
    jsr ob_anim
@flying:
    jsr ob_move
    lda ob_aux,x
    clc
    adc #3
    sta oz_t0
    eor ob_aux,x
    sta oz_t1                   ; bit 7 set on every 43F half-period crossing!
    lda oz_t0
    sta ob_aux,x
    ldy #50
    jsr oz_swing
    jsr oz_set_y_from_base
    ; Shield while X >= the player's X.
    lda #ofl_shootable | ofl_harmful | ofl_shield
    tay
    lda ob_xl,x
    cmp player_x
    lda ob_xh,x
    sbc player_x+1
    bcs :+
    ldy #ofl_shootable | ofl_harmful
:
    tya
    sta ob_flags,x
    ; Toggle rising/falling sprite on every 43F half-period crossing (bit 7 flip).
    bit oz_t1
    bpl @fk_done
    lda ob_aux,x
    bmi @fk_fall
    lda #<rf_AEB5
    ldy #>rf_AEB5
    jmp ob_anim
@fk_fall:
    lda #<rf_AEBF
    ldy #>rf_AEBF
    jmp ob_anim
@fk_done:
    rts

; --- Red Arremer (type $05) -------------------------------------------------------------
; docs/revision-g-enemy-behaviour.md. States (ob_state): 0 sleeping until the player is
; within 96 px (X) and 48 px (Y), 1 waking (16 frames, $0001), 2 walking ($0100), 3
; shooting ($0102), 4 flying ($0101), 5 coming down to the ground, 6 keeping its distance
; ($0103), 7 dodging a shot ($0105), 8 the level rush and 9 the swoop ($0106), 10 powering
; up ($0104). Three hits.
; Fields: ob_t0 fire timer (+$06), ob_t1 rush timer (+$07), ob_t2 state timer, ob_aux fly
; count (+$08, every 8 frames), ob_aux2 its table index, ob_by_l the ground Y, ob_by_h the
; power-up count (+$09, every 32 frames), ob_var the power stage (+$0D), ob_step the phase.
oz_arremer_fire: .byte 90, 100, 220, 130, 160, 180, 200, 120
oz_arremer_rush: .byte 72, 136, 85, 92, 108, 144, 70, 49
oz_arremer_flyt: .byte 10, 20, 30, 40, 50, 60
; By the power stage: fly 1.75 / 2.0, distance 2.13 / 2.25, dodge 1.13 / 1.38, rush
; 2.13 / 2.38 px (8.8).
oz_arremer_fly_v:   .byte $c0, $00
oz_arremer_dist_v:  .byte $20, $40
oz_arremer_dodge_v: .byte $20, $60
oz_arremer_rush_v:  .byte $20, $60
oz_arremer_dth:     .byte 85, 77

oz_arremer:
    lda ob_state,x
    bne @not_sleeping
    lda #ofl_shootable | ofl_harmful
    sta ob_flags,x
    lda ob_t2,x
    bne :+
    inc ob_t2,x
    lda #<rf_4BAC
    ldy #>rf_4BAC
    jsr ob_anim
:
    jsr oz_rel_player
    jsr oz_abs_d
    cmp #97
    bcs @out
    cpy #49
    bcs @out
    lda #1
    sta ob_state,x
    lda #16
    sta ob_t0,x
@out:
    rts
@not_sleeping:
    cmp #1
    bne @awake
    dec ob_t0,x
    bne @out
    ; $0003: three hits, the timers from the table of difficulty row 0.
    lda #2
    sta ob_hp,x
    lda oz_arremer_fire
    sta ob_t0,x
    lda oz_arremer_rush
    sta ob_t1,x
    lda oz_arremer_flyt
    sta ob_aux,x
    lda #1
    sta ob_aux2,x
    lda #50                     ; 50 x 32 = 1,600 frames
    sta ob_by_h,x
    lda #0
    sta ob_var,x
    lda ob_yl,x
    sta ob_by_l,x
    jmp oz_arremer_walk
@awake:
    asl a
    tay
    lda @states-3,y
    pha
    lda @states-4,y
    pha
    rts
@states:
    .word oz_arremer_walking - 1, oz_arremer_shoot - 1, oz_arremer_fly - 1
    .word oz_arremer_down - 1, oz_arremer_distance - 1, oz_arremer_dodge - 1
    .word oz_arremer_rush_level - 1, oz_arremer_swoop - 1, oz_arremer_power - 1

; --- walking ($0100) and its checks ---
oz_arremer_walking:
    lda ob_flash,x
    beq :+
    rts
:
    jsr oz_arremer_threat
    bcc :+
    jmp oz_arremer_start_dodge
:
    jsr oz_face_player_keep
    jsr oz_arremer_speed
    jsr ob_move
    ; Fire (+$06).
    dec ob_t0,x
    bne :+
    jmp oz_arremer_start_shoot
:
    ; Rush (+$07).
    dec ob_t1,x
    bne :+
    jmp oz_arremer_rush_due
:
    ; Fly (+$08, every 8 frames).
    lda rs_frame
    and #7
    bne :+
    dec ob_aux,x
    bne :+
    ldy ob_aux2,x
    lda oz_arremer_flyt,y
    sta ob_aux,x
    iny
    cpy #6
    bcc @idx
    ldy #0
@idx:
    tya
    sta ob_aux2,x
    jmp oz_arremer_takeoff
:
    ; Power up (+$09, every 32 frames, stage 0 only).
    lda ob_var,x
    bne :+
    lda rs_frame
    and #31
    bne :+
    dec ob_by_h,x
    bne :+
    jmp oz_arremer_start_power
:
    ; Distance: outside 48-112 px.
    jsr oz_rel_player
    jsr oz_abs_d
    cmp #48
    bcc :+
    cmp #113
    bcc @done
:
    jmp oz_arremer_start_distance
@done:
    rts

; Walk toward ob_dir at 0.80 px.
oz_arremer_speed:
    lda #$cd
    ldy #0
    jmp ob_set_vx_dir

oz_face_player_keep:
    lda ob_dir,x
    pha
    jsr oz_face_player
    pla
    cmp ob_dir,x
    beq :+
    jmp oz_arremer_walk_anim
:
    rts

oz_arremer_walk:
    lda #2
    sta ob_state,x
    lda #ofl_shootable | ofl_harmful
    sta ob_flags,x
    lda #0
    sta ob_step,x
    sta ob_vyf,x
    sta ob_vyi,x
    jsr oz_face_player
oz_arremer_walk_anim:
    lda #<rf_4DBB
    ldy #>rf_4DBB
    sta oz_t2
    sty oz_t3
    lda #<rf_4DA7
    ldy #>rf_4DA7
    jmp oz_anim_lr

; C set when a player shot is within 64 px on the player's side of it and near its
; height (arcade $B742: |dx| > 84 stage 0, > 76 stage 1).
oz_arremer_threat:
    jsr oz_rel_player
    jsr oz_abs_d
    ldy ob_var,x
    cmp oz_arremer_dth,y
    bcc @no
    lda #254 - 12
    sec
    sbc ob_yl,x
    sta oz_t2                   ; FC Y of its middle (feet 254 - Y, 12 up)
    ldy #ap_max_shots - 1
@shot:
    lda ps_active,y
    beq @next
    cmp #ap_shot_spent
    beq @next
    lda ps_y_hi,y
    bne @next
    lda ps_y,y
    sec
    sbc oz_t2
    clc
    adc #24
    cmp #48
    bcs @next
    ; sdx = shot X - its X: on the player's side and within 64 px.
    lda ps_x_lo,y
    sec
    sbc ob_xl,x
    sta oz_t0
    lda ps_x_hi,y
    sbc ob_xh,x
    sta oz_t1
    eor oz_dx+1
    bmi @next                   ; the other side
    lda ps_vx,y
    beq @next
    eor oz_t1
    bpl @next                   ; moving away from the enemy
    lda oz_t1
    bpl :+
    lda oz_t0
    eor #$ff
    clc
    adc #1
    sta oz_t0
    lda oz_t1
    eor #$ff
    adc #0
    sta oz_t1
:
    lda oz_t1
    bne @next
    lda oz_t0
    cmp #64
    bcs @next
    sec
    rts
@next:
    dey
    bpl @shot
@no:
    clc
    rts

; --- shooting ($0102): 7 frames to fire, then 6 frames of recovery ---
oz_arremer_start_shoot:
    lda #3
    sta ob_state,x
    lda #13
    sta ob_t2,x
    jsr ob_stop
    lda #<rf_4C58
    ldy #>rf_4C58
    sta oz_t2
    sty oz_t3
    lda #<rf_4C53
    ldy #>rf_4C53
    jmp oz_anim_lr

oz_arremer_shoot:
    lda ob_t2,x
    cmp #7
    bne @tick
    lda ob_xl,x
    sta oz_t0
    lda ob_xh,x
    sta oz_t1
    lda ob_yl,x
    clc
    adc #16
    sta oz_t2
    lda ob_yh,x
    adc #0
    sta oz_t3
    stx oz_obj
    lda #<rf_FDD7
    ldy #>rf_FDD7
    jsr oz_aimed_shot
    ldx oz_obj
    bcs @out                    ; Keep the attack ready while all shot slots are full.
@tick:
    dec ob_t2,x
    bne @out
    jsr oz_random
    and #7
    tay
    lda oz_arremer_fire,y
    sta ob_t0,x
    lda ob_step,x
    beq @back_walk
    cmp #2
    bne :+
    jmp oz_arremer_resume_hover
:
    jmp oz_arremer_resume_fly
@back_walk:
    jmp oz_arremer_walk
@out:
    rts

; --- flying ($0101): rise during the approach, then fly 80 px past the player ---
oz_arremer_takeoff:
    lda #4
    sta ob_state,x
    jsr oz_face_player
    jsr oz_arremer_fly_speed
oz_arremer_set_rise:
    lda #0
    sta ob_step,x
    lda #21
    sta ob_t2,x
    lda #$40
    sta ob_vyf,x
    lda #6
    sta ob_vyi,x
oz_arremer_fly_anim:
    lda #<rf_4E09
    ldy #>rf_4E09
    sta oz_t2
    sty oz_t3
    lda #<rf_4DFF
    ldy #>rf_4DFF
    jmp oz_anim_lr

oz_arremer_decel:
    lda ob_vyf,x
    sec
    sbc #$50
    sta ob_vyf,x
    bcs :+
    dec ob_vyi,x
:
    rts

oz_arremer_fly:
    jsr ob_move
    lda ob_step,x
    bne @glide
    jsr oz_arremer_decel
    dec ob_t2,x
    bne @out
    inc ob_step,x
    lda #0
    sta ob_vyf,x
    sta ob_vyi,x
    jmp oz_arremer_resume_fly
@out:
    rts
@glide:
    cmp #2
    beq @wait
    dec ob_t0,x
    bne :+
    jmp oz_arremer_start_shoot
:
    dec ob_t1,x
    bne :+
    jmp oz_arremer_rush_due
:
    dec ob_t2,x
    beq @stop
    ; 80 px past the player: stop.
    jsr oz_rel_player
    jsr oz_abs_d
    cmp #80
    bcc @out
    lda ob_dir,x
    eor #1                      ; flying right (0): past when the player is left
    beq :+
    lda oz_dx+1
    bpl @out
    bmi @stop
:
    lda oz_dx+1
    bmi @out
@stop:
    lda #2
    sta ob_step,x
    lda #5
    sta ob_t2,x
    jmp ob_stop
@wait:
    dec ob_t2,x
    bne @out
    jmp oz_arremer_start_down

oz_arremer_resume_fly:
    lda #4
    sta ob_state,x
    lda #160                    ; Limit pursuit if the player keeps ahead.
    sta ob_t2,x
    jsr oz_arremer_fly_speed
    jmp oz_arremer_fly_anim

oz_arremer_fly_speed:
    ldy ob_var,x
    lda oz_arremer_fly_v,y
    iny                         ; 1.xx normally, 2.xx powered up.
    jmp ob_set_vx_dir

; --- down to the ground in 16 frames ---
oz_arremer_start_down:
    lda #5
    sta ob_state,x
    lda #16
    sta ob_t2,x
    jsr ob_stop
    ; vy = -(Y - ground) / 16 (8.8)
    lda ob_yl,x
    sec
    sbc ob_by_l,x
    bcs :+
    lda #0
:
    sta oz_t0
    lda #0
    sta oz_t1
    ldy #4
:
    asl oz_t0
    rol oz_t1
    dey
    bne :-
    lda #0
    sec
    sbc oz_t0
    sta ob_vyf,x
    lda #0
    sbc oz_t1
    sta ob_vyi,x
    jmp oz_arremer_fly_anim

oz_arremer_down:
    jsr ob_move
    dec ob_t2,x
    bne :+
    lda ob_by_l,x
    sta ob_yl,x
    lda #0
    sta ob_yh,x
    sta ob_yf,x
    jmp oz_arremer_walk
:
    rts

; --- keeping its distance ($0103): away within 80 px, closer beyond, 7-27 frames ---
oz_arremer_start_distance:
    lda #6
    sta ob_state,x
    jsr oz_random
    and #15
    clc
    adc #7
    sta ob_t2,x
    jsr oz_face_player
    jsr oz_rel_player
    jsr oz_abs_d
    cmp #81
    bcs :+
    lda ob_dir,x
    eor #1
    sta ob_dir,x
:
    ldy ob_var,x
    lda oz_arremer_dist_v,y
    ldy #2
    jsr ob_set_vx_dir
    jmp oz_arremer_walk_anim

oz_arremer_distance:
    lda ob_flash,x
    bne @out
    jsr oz_arremer_threat
    bcc :+
    jmp oz_arremer_start_dodge
:
    jsr ob_move
    dec ob_t0,x
    bne :+
    jmp oz_arremer_start_shoot
:
    dec ob_t2,x
    bne @out
    jmp oz_arremer_walk
@out:
    rts

; --- Dodge ($0105): 21F vertical rise (~68 px, 0 VX), then hover up to 48F ---
; drifting horizontally at 1.125/1.375 px/F while ticking Fire & Rush timers.
oz_arremer_start_dodge:
    lda #7
    sta ob_state,x
    jsr ob_stop
    jmp oz_arremer_set_rise

oz_arremer_resume_hover:
    lda #7
    sta ob_state,x
    lda #1
    sta ob_step,x
    lda #48
    sta ob_t2,x
    jsr ob_stop
    jsr oz_face_player
    ldy ob_var,x
    lda oz_arremer_dodge_v,y
    ldy #1                      ; arcade $BBBF: 1.125 / 1.375 px/F horizontal hover drift
    jsr ob_set_vx_dir
    jmp oz_arremer_fly_anim

oz_arremer_dodge:
    lda ob_flash,x
    bne @out
    jsr ob_move
    lda ob_step,x
    bne @hover
    jsr oz_arremer_decel
    dec ob_t2,x
    bne @out
    jmp oz_arremer_resume_hover
@hover:
    dec ob_t0,x
    bne :+
    lda #2                      ; return to hover after shoot
    sta ob_step,x
    jmp oz_arremer_start_shoot
:
    dec ob_t1,x
    bne :+
    jmp oz_arremer_rush_due
:
    dec ob_t2,x
    bne @out
    jmp oz_arremer_start_down
@out:
    rts

; --- the rush ($0106) ---
oz_arremer_rush_due:
    jsr oz_random
    and #7
    tay
    lda oz_arremer_rush,y
    sta ob_t1,x
oz_arremer_start_rush:
    jsr oz_face_player
    jsr oz_rel_player
    jsr oz_abs_d
    lda oz_dy+1
    bmi @level                  ; below the player
    cpy #17
    bcs @swoop
@level:
    ; Within 16 px of the player's height: across at 2.13 px to 64 px past.
    lda #8
    sta ob_state,x
    lda #120
    sta ob_t2,x
    ldy ob_var,x
    lda oz_arremer_rush_v,y
    ldy #2
    jsr ob_set_vx_dir
    jmp oz_arremer_fly_anim
@swoop:
    ; Arcade $BC2E: abort swoop to dodge hover if |dx| >= 128 px!
    cmp #128
    bcc @swoop_go
    jmp oz_arremer_resume_hover
@swoop_go:
    ; Higher: down to where the player is in 43 frames, then climb up on the other side.
    lda #9
    sta ob_state,x
    lda #0
    sta ob_step,x
    lda #43
    sta ob_t2,x
    lda oz_dx
    ldy oz_dx+1
    jsr oz_mul6
    sta ob_vxi,x
    lda oz_t0
    sta ob_vxf,x
    lda #0
    sec
    sbc oz_dy
    pha
    lda #0
    sbc oz_dy+1
    tay
    pla
    jsr oz_mul6
    sta ob_vyi,x
    lda oz_t0
    sta ob_vyf,x
    jmp oz_arremer_fly_anim

; A/Y = signed 16-bit d: oz_t0 = low and A = high byte of d x 6 (8.8 speed of d/42.7).
oz_mul6:
    sta oz_t0
    sty oz_t1
    asl oz_t0
    rol oz_t1                   ; 2d
    lda oz_t0
    sta oz_t2
    lda oz_t1
    sta oz_t3
    asl oz_t0
    rol oz_t1                   ; 4d
    lda oz_t0
    clc
    adc oz_t2
    sta oz_t0
    lda oz_t1
    adc oz_t3
    rts

oz_arremer_rush_level:
    jsr ob_move
    dec ob_t2,x
    beq @back
    jsr oz_rel_player
    jsr oz_abs_d
    cmp #64
    bcc @out
    lda ob_dir,x
    beq :+
    lda oz_dx+1                 ; rushing left: past when the player is right of it
    bpl @back
    rts
:
    lda oz_dx+1
    bmi @back
@out:
    rts
@back:
    lda ob_yl,x
    cmp ob_by_l,x
    beq :+
    jmp oz_arremer_start_down
:
    jmp oz_arremer_walk

oz_arremer_swoop:
    jsr ob_move
    dec ob_t2,x
    bne @out
    lda ob_step,x
    bne @up_done
    inc ob_step,x
    lda #43
    sta ob_t2,x
    lda #0
    sec
    sbc ob_vyf,x
    sta ob_vyf,x
    lda #0
    sbc ob_vyi,x
    sta ob_vyi,x
@out:
    rts
@up_done:
    jmp oz_arremer_resume_hover

; --- powering up ($0104): 80 frames blinking, non-colliding ---
oz_arremer_start_power:
    lda #10
    sta ob_state,x
    lda #80
    sta ob_t2,x
    lda #0                      ; arcade -$10 = 2: non-colliding during 80F blink
    sta ob_flags,x
    lda #1
    sta ob_var,x
    jmp ob_stop

oz_arremer_power:
    lda #2
    sta ob_flash,x
    dec ob_t2,x
    bne :+
    jmp oz_arremer_walk
:
    rts

; --- Unicorn (type $08) -------------------------------------------------------------------
; Arcade $C350-$CB60 (docs/revision-g-enemy-behaviour.md):
; 0 waiting for screen, 1 grounded wake-up (48F, or early wake after 4 hits),
; 2 walk/pause/spacing ($0100/$0104: 10-45F segments, 0.53 px/F, retreat/back-jump if close),
; 3 aimed/dodge/back jump (vy=6.0 two-stage gravity, vx scaled to distance 0.5..2.0 px/F),
; 4 charging (1.80 px/F to 16 px past player), 5 aim stop (25F) + 3.0 px/F horizontal shot,
; 6 40-frame aiming-walk lead-in before state 5. Ten hits.
oz_unicorn:
    lda ob_state,x
    bne @not_wait
    lda #ofl_shootable | ofl_harmful
    sta ob_flags,x
    lda ob_xl,x
    sec
    sbc camera_low
    tay
    lda ob_xh,x
    sbc camera_high
    bne @out
    cpy #248                    ; wait until Unicorn enters the right side of the screen
    bcs @out
    lda #1
    sta ob_state,x
    lda #48                     ; arcade $C470: 48-frame grounded wake-up pause
    sta ob_t0,x
    lda oz_boss_seen
    bne :+
    inc oz_boss_seen
    lda #snd_song_boss
    jsr call_bank8_play_song
:
    lda #<rf_4FAB               ; grounded ready stance facing left
    ldy #>rf_4FAB
    jsr ob_anim
@out:
    rts
@not_wait:
    cmp #1
    bne @active
    ; Arcade $C470: 4 hits during wake-up (hp 9 -> 5) immediately triggers battle!
    lda ob_hp,x
    cmp #6
    bcc @wake_now
    dec ob_t0,x
    bne @out
@wake_now:
    jmp oz_unicorn_walk
@active:
    jsr @active_step
    ; Keep Unicorn inside the Stage 1 boss arena [3344, 3552] ($0D10..$0DE0).
    lda ob_xh,x
    cmp #13
    bcc @clamp_l
    bne @clamp_r
    lda ob_xl,x
    cmp #$10
    bcc @clamp_l
    cmp #$e0
    bcc @clamp_ok
@clamp_r:
    lda #$e0
    bne @clamp_set
@clamp_l:
    lda #$10
@clamp_set:
    sta ob_xl,x
    lda #13
    sta ob_xh,x
@clamp_ok:
    rts
@active_step:
    asl a
    tay
    lda @uni_st-3,y
    pha
    lda @uni_st-4,y
    pha
    rts
@uni_st:
    .word oz_unicorn_walking-1, oz_unicorn_jump-1, oz_unicorn_charge-1
    .word oz_unicorn_aim-1, oz_unicorn_aim_walk-1

oz_unicorn_walk:
    lda #2
    sta ob_state,x
    jsr oz_face_player
    lda #51
    jsr oz_uni_rnd64
    sta ob_t0,x                 ; next jump or charge
    lda #22
    jsr oz_uni_rnd64
    sta ob_t1,x                 ; next aiming-walk / shot
    jsr oz_uni_seg_t
oz_unicorn_set_walk_v:
    lda #0
    sta ob_step,x               ; 0 = moving, 1 = paused
oz_uni_walk_vx:
    pha
    lda #$88                    ; 0.53 px/F toward player
    ldy #0
    jsr ob_set_vx_dir
    pla
    tay
    jmp oz_uni_anim

oz_uni_rnd64:
    sta oz_t0
    jsr oz_random
    and #63
    clc
    adc oz_t0
    rts

oz_unicorn_walking:
    jsr oz_fall
    ; A shot coming within 56 px in front: dodge jump (after landing walk window).
    lda ob_t0,x
    cmp #32
    bcs :+
    jsr oz_shot_near
    bcs @do_leap
:
    dec ob_t1,x
    bne @no_aim
    ; Arcade $0105 lead-in: 40-frame aiming-walk before 25-frame stop & fire.
    lda #6
    sta ob_state,x
    lda #40
    sta ob_t0,x
    jsr oz_face_player
    lda #8                      ; arcade $4FF9: aim-walk anim (rf_4FFF/rf_502D)
    bne oz_uni_walk_vx
@no_aim:
    dec ob_t0,x
    bne @seg_check
    jsr oz_random
    and #1
    bne @do_charge
@do_leap:
    jmp oz_unicorn_leap
@do_charge:
    ; Charge (1.797 px/F = $01CC to 16 px past player, arcade $C910).
    lda #4
    sta ob_state,x
    lda #0
    sta ob_t2,x
    jsr oz_face_player
    lda #$cc
    ldy #1
    jsr ob_set_vx_dir
    ldy #0                      ; arcade $C94F: walk anim during charge
    jmp oz_uni_anim
@seg_check:
    ; Arcade $0100/$0104: evaluate distance at each 10-45F segment boundary.
    dec ob_aux,x
    bne @walk_stomp
    jsr oz_uni_seg_t
    jsr oz_face_player
    jsr oz_rel_player
    jsr oz_abs_d
    cmp #64
    bcs @not_close
    ; Close (< 64 px): 50% back-jump away, 50% back-walk away.
    jsr oz_random
    and #1
    bne :+
    jmp oz_unicorn_back_jump
:
    lda #2
    sta ob_step,x
    lda #$88
    ldy #0
    jmp oz_uni_set_back_vx
@not_close:
    cmp #128
    bcs @approach_seg
    ; Mid range (64..127 px): 25% pause in place, 75% approach.
    jsr oz_random
    and #3
    bne @approach_seg
    jmp oz_uni_pause
@approach_seg:
    jmp oz_unicorn_set_walk_v
@walk_stomp:
    lda ob_step,x
    bne @out                    ; paused: no stomp SFX
    lda ob_t0,x
    and #31                     ; arcade $C5E8: stomp SFX every 32 frames while walking
    beq oz_stomp_se
@out:
    rts

oz_stomp_se:
    lda #snd_se_stomp
    jmp call_bank8_play_se

oz_uni_pause:
    lda #1
    sta ob_step,x
    jmp ob_stop

oz_uni_seg_t:
    jsr oz_random
    and #31
    clc
    adc #14
    sta ob_aux,x
    rts

oz_uni_set_back_vx:
    pha
    lda ob_dir,x
    eor #1
    sta ob_dir,x
    pla
    jsr ob_set_vx_dir
    lda ob_dir,x
    eor #1
    sta ob_dir,x
    rts

oz_unicorn_leap:
    jsr oz_face_player
    lda #6
    jsr oz_uni_jmp_init
    ; Arcade $C7B4 distance-scaled aimed jump VX (0.43, 1.24, 1.43, 2.26 px/F).
    jsr oz_rel_player
    jsr oz_abs_d
    lsr a
    lsr a
    lsr a
    lsr a
    lsr a
    cmp #4
    bcc :+
    lda #3
:
    tay
    lda oz_uni_jxf,y
    pha
    lda oz_uni_jxi,y
    tay
    pla
    jsr ob_set_vx_dir
    jmp oz_unicorn_leap_anim
oz_unicorn_back_jump:
    lda #6                      ; arcade $C70A: VY = +6.0, VX = ±1.242 ($013E)
    jsr oz_uni_jmp_init
    lda #$3e
    ldy #1
    jsr oz_uni_set_back_vx
oz_unicorn_leap_anim:
    ldy #12
oz_uni_anim:
    lda oz_uni_an_tbl,y
    sta oz_t2
    lda oz_uni_an_tbl+1,y
    sta oz_t3
    lda oz_uni_an_tbl+2,y
    pha
    lda oz_uni_an_tbl+3,y
    tay
    pla
    jmp oz_anim_lr
oz_uni_an_tbl:
    .word rf_4FAB, rf_4F7D      ; 0: walk
    .word rf_508E, rf_5081      ; 4: aim
    .word rf_502D, rf_4FFF      ; 8: charge
    .word rf_4FEC, rf_4FDF      ; 12: leap
    .word rf_FDB3, rf_FDAB      ; 16: boss shot

oz_uni_jmp_init:
    sta ob_vyi,x
    lda #3
    sta ob_state,x
    lda #0
    sta ob_vyf,x
    sta ob_t2,x
    rts
oz_uni_jxi: .byte 0, 1, 1, 2
oz_uni_jxf: .byte $6f, $3e, $6e, $42

oz_unicorn_aim_walk:
    jsr oz_fall
    dec ob_t0,x
    bne @aw_out
    ; Transition to 25-frame stationary aim (arcade $507B) before firing.
    lda #5
    sta ob_state,x
    lda #25
    sta ob_t0,x
    jsr ob_stop
    jsr oz_face_player
    ldy #4
    jmp oz_uni_anim
@aw_out:
    rts

; C set when a player shot is within 56 px in front of object X, near its height.
oz_shot_near:
    ldy #0
@shot:
    lda ps_active,y
    beq @next
    lda ps_x_lo,y
    sec
    sbc ob_xl,x
    sta oz_t0
    lda ps_x_hi,y
    sbc ob_xh,x
    sta oz_t1
    lda ob_dir,x
    beq @right
    ; Facing left: the shot X - X in -56 .. 0.
    lda oz_t1
    cmp #$ff
    bne @next
    lda oz_t0
    cmp #256 - 56
    bcs @found
    bcc @next
@right:
    lda oz_t1
    bne @next
    lda oz_t0
    cmp #57
    bcc @found
@next:
    iny
    cpy #ap_max_shots
    bne @shot
    clc
    rts
@found:
    sec
    rts

; Up from 6.0 px with gravity 0.3125 for 16 frames and 0.098 for 10, then down.
oz_unicorn_jump:
    inc ob_t2,x
    lda ob_t2,x
    sec
    sbc #17
    cmp #10
    lda #$50
    bcs @grav
    lda #$19
@grav:
    sta oz_t0
    lda ob_vyf,x
    sec
    sbc oz_t0
    sta ob_vyf,x
    lda ob_vyi,x
    sbc #0
    sta ob_vyi,x
    jsr ob_move
    lda ob_vyi,x
    bpl @out
    jsr oz_on_ground
    bcc @out
    jsr oz_snap_ground
    jsr oz_stomp_se             ; arcade $C858: heavy stomp + 15F recovery pause on landing
    jsr oz_unicorn_walk
    lda #15
    sta ob_aux,x
    jmp oz_uni_pause
@out:
    rts

oz_unicorn_charge:
    jsr oz_fall
    inc ob_t2,x
    lda ob_t2,x
    and #15                     ; arcade $C949: stomp SFX every 16 frames while charging
    bne :+
    jsr oz_stomp_se
:
    jsr oz_rel_player
    lda ob_dir,x
    beq @chg_right
    ; Charging left: stop once 16 px LEFT of player (oz_dx = player_x - ob_x >= +16).
    lda oz_dx+1
    bmi @chg_cont
    bne @stop
    lda oz_dx
    cmp #16
    bcs @stop
@chg_cont:
    rts
@chg_right:
    ; Charging right: stop once 16 px RIGHT of player (oz_dx = player_x - ob_x <= -16 -> oz_dx+16 < 0).
    lda oz_dx
    clc
    adc #16
    lda oz_dx+1
    adc #0
    bmi @stop
    rts
@stop:
    jmp oz_unicorn_walk

oz_unicorn_aim:
    jsr oz_fall
    dec ob_t0,x
    bne @out
    ; The shot (type 1): level, 3.0 px the way it faces.
    lda ob_xl,x
    sta oz_t0
    lda ob_xh,x
    sta oz_t1
    lda ob_yl,x                 ; arcade $CAA7: exact (X, Y), zero Y offset
    sta oz_t2
    lda #0                      ; Stage 1 boss arena is always page 0 (ob_yh == 0)
    sta oz_t3
    lda ob_dir,x
    pha
    stx oz_obj
    lda #ok_shot
    ldy #0
    jsr oz_spawn
    pla
    bcs @back
    sta ob_dir,x
    lda #ofl_harmful
    sta ob_flags,x
    lda #0
    sta ob_carry,x
    ldy #3
    jsr ob_set_vx_dir
    ldy #16
    jsr oz_uni_anim
@back:
    ldx oz_obj
    jmp oz_unicorn_walk
@out:
    rts

; --- Magician (type $07): appears above a tombstone after 15 hits, casts frog spell ---
oz_check_magician:
    lda ap_mag_req
    beq @done
    lda oz_kind_cnt + ok_magician
    bne @done                   ; Stage 1 limit: 1 Magician at a time
    lda #0
    sta ap_mag_req
    lda ap_mag_x
    sta oz_t0
    lda ap_mag_x+1
    sta oz_t1
    lda ap_mag_y
    sta oz_t2
    lda #0
    sta oz_t3
    tay
    lda #ok_magician
    jsr oz_spawn
    bcs @done
    lda #0
    sta ob_carry,x
    sta ob_flags,x              ; invulnerable while blinking in
    lda #60
    sta ob_t0,x
    jsr oz_face_player
    lda #0
    jsr oz_mag_pose
    lda #snd_se_rise
    jmp call_bank8_play_se
@done:
    rts

; Arcade $C256. State 0: hunched pose ($4EFB/$4F03 by facing) blinking in 60F (every
; other 2F the blank $A4AB); State 1: hunched 20F, then the winged pose ($4F0B/$4F15) and
; the frog spell; State 2: winged 20F; State 3: hunched, re-faced, blinking out 60F.
oz_magician:
    lda ob_state,x
    beq @blink
    cmp #1
    beq @windup
    cmp #2
    bne @blink
    jmp @post_cast
@blink:
    lda ob_t0,x
    and #2                      ; 0 hunched, 2 the blank $A4AB
    jsr oz_mag_pose
    dec ob_t0,x
    bne @ret0
    lda ob_state,x
    beq :+
    jmp ob_free
:
    lda #1
    sta ob_state,x
    lda #20
    sta ob_t0,x
    lda #ofl_shootable | ofl_harmful
    sta ob_flags,x
@ret0:
    rts
@windup:
    dec ob_t0,x
    bne @ret0
    lda #2
    sta ob_state,x
    lda #20
    sta ob_t0,x
    jsr oz_face_player
    lda #1                      ; winged casting pose
    jsr oz_mag_pose
    ; Spawn frog spell (ok_shot, ob_var=1) horizontally at 1.5 px/F toward player.
    lda ob_xl,x
    sta oz_t0
    lda ob_xh,x
    sta oz_t1
    lda ob_yl,x
    sec
    sbc #10
    sta oz_t2
    lda ob_yh,x
    sbc #0
    sta oz_t3
    lda ob_dir,x
    pha
    stx oz_obj
    lda #ok_shot
    ldy #1                      ; ob_var = 1 -> frog transformation spell
    jsr oz_spawn
    pla
    bcs @cast_done
    sta ob_dir,x
    lda #ofl_harmful
    sta ob_flags,x
    lda #0
    sta ob_carry,x
    lda #$80                    ; 1.5 px/F (arcade: 3 px per 2 frames)
    ldy #1
    jsr ob_set_vx_dir
    lda #<rf_FD8A               ; arcade $FD8A (shape 3): Magician frog spell
    ldy #>rf_FD8A
    jsr ob_anim
    lda #snd_se_efire
    jsr call_bank8_play_se
@cast_done:
    ldx oz_obj
    rts
@post_cast:
    dec ob_t0,x
    bne @out
    lda #3
    sta ob_state,x
    lda #60
    sta ob_t0,x
    lda #0
    sta ob_flags,x
    jsr oz_face_player
    lda #snd_se_rise
    jmp call_bank8_play_se
@out:
    rts

; A = 0 hunched, 1 winged, 2 blank ($A4AB). Arcade tables $4EF3/$4EF7: player to the left -> $4EFB/$4F0B,
; player to the right -> $4F03/$4F15 (the frames carry their own flips).
oz_mag_pose:
    asl a
    ora ob_dir,x                ; ob_dir 0 right, 1 left
    tay
    lda oz_mag_lo,y
    pha
    lda oz_mag_hi,y
    tay
    pla
    jmp ob_anim
oz_mag_lo: .byte <rf_4F03, <rf_4EFB, <rf_4F15, <rf_4F0B, <rf_A4AB, <rf_A4AB
oz_mag_hi: .byte >rf_4F03, >rf_4EFB, >rf_4F15, >rf_4F0B, >rf_A4AB, >rf_A4AB
