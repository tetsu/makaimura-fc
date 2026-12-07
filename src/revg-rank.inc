; Stage 1 difficulty-rank tables (arcade bank4/fixed, rows 0-3 by rk_row), in BANK12 at
; $8000 for Stage 1. Called from the Bank 6 enemies; all keep X.

; Y = list index (oz_cd_base + oz_cd_idx) -> A. Arcade bank4 $5DED: rows 1-3 share a list.
rkt_cd:
    lda rk_row
    beq :+
    lda rkt_cd1,y
    rts
:
    lda rkt_cd0,y
    rts
rkt_cd0:
    .byte 60, 100, 20, 80, 20, 60, 80
    .byte 20, 20, 20, 20, 20, 20, 20
    .byte 60, 100, 120, 80, 100, 60, 240
rkt_cd1:
    .byte 30, 50, 60, 40, 30, 20, 70
    .byte 20, 20, 20, 20, 20, 20, 20
    .byte 30, 50, 60, 40, 30, 60, 70

; Y = row * 8 + Y.
rkt_y8:
    sty z:oz_t0
    lda rk_row
    asl a
    asl a
    asl a
    ora z:oz_t0
    tay
    rts

; Crow perch time, Y = 0-7 (bank4 $4B84).
rkt_crow:
    jsr rkt_y8
    lda rkt_crow_t,y
    rts
rkt_crow_t:
    .byte 80, 180, 125, 160, 60, 10, 110, 165
    .byte 80, 170, 38, 92, 35, 115, 99, 165
    .byte 50, 66, 45, 165, 72, 88, 55, 145
    .byte 20, 30, 40, 36, 53, 25, 33, 27

; Plant fire waits (bank4 $571B). rkt_plant_first: the first; rkt_plant_next: steps ob_aux
; through the row's list, wrapping.
rkt_plant_first:
    ldy #0
    beq rkt_plant_at
rkt_plant_next:
    inc ob_aux,x
    ldy rk_row
    lda rkt_plant_len,y
    ldy ob_aux,x
    sta z:oz_t0
    cpy z:oz_t0
    bcc rkt_plant_at
    ldy #0
    tya
    sta ob_aux,x
rkt_plant_at:
    tya
    ldy rk_row
    clc
    adc rkt_plant_ofs,y
    tay
    lda rkt_plant_t,y
    rts
rkt_plant_len: .byte 21, 25, 25, 25
rkt_plant_ofs: .byte 0, 21, 46, 71
rkt_plant_t:
    .byte 65, 70, 8, 80, 8, 55, 60, 85, 80, 90, 33, 73, 75, 90, 45, 9, 79, 29, 80, 45, 53
    .byte 73, 45, 58, 38, 79, 8, 44, 45, 90, 10, 10, 93, 79, 64, 10, 70, 8, 38, 8, 68, 18, 25, 20, 15, 43
    .byte 23, 45, 68, 8, 9, 10, 34, 45, 90, 70, 10, 63, 19, 14, 70, 30, 8, 38, 8, 18, 28, 45, 30, 25, 13
    .byte 23, 45, 48, 8, 9, 34, 12, 45, 7, 33, 7, 53, 29, 24, 50, 50, 8, 78, 8, 28, 28, 15, 73, 35, 50

; Y = ($9A >> 3) & 7, the half-row.
rkt_half:
    lda rk_cur+1
    and #$38
    lsr a
    lsr a
    lsr a
    tay
    rts

; Woody Pig wait before the shoot pose ($A19E).
rkt_pig_wait:
    jsr rkt_half
    lda rkt_pig_wait_t,y
    rts
rkt_pig_wait_t: .byte 26, 22, 20, 17, 16, 14, 10, 6

; Y = shots in use; C set when at the cap ($A22A).
rkt_pig_cap:
    tya
    ldy rk_row
    cmp rkt_pig_cap_t,y
    rts
rkt_pig_cap_t: .byte 1, 2, 4, 5

; Y = pig angle. For 0 (right) / 8 (left) sets the row's horizontal speed (bank4 $4796,
; ob_by_l bit 0 = the fast variant) and returns C set; else C clear. Keeps Y.
rkt_pig_vx:
    cpy #0
    beq :+
    cpy #8
    beq :+
    clc
    rts
:
    sty z:oz_t1
    lda rk_row
    asl a
    sta z:oz_t0
    lda ob_by_l,x
    and #1
    ora z:oz_t0
    tay
    lda rkt_pig_vf,y
    sta ob_vxf,x
    lda rkt_pig_vi,y
    sta ob_vxi,x
    ldy z:oz_t1
    beq :+
    lda #0
    sec
    sbc ob_vxf,x
    sta ob_vxf,x
    lda #0
    sbc ob_vxi,x
    sta ob_vxi,x
:
    sec
    rts
;                normal fast  (rows 0-3)
rkt_pig_vf: .byte $8d, $40, $cd, $40, $00, $40, $40, $a0
rkt_pig_vi: .byte $01, $02, $01, $02, $02, $02, $02, $02

; Flying Knight speed -> A lo, Y hi ($AEC9).
rkt_knight_v:
    ldy rk_row
    lda rkt_knight_f,y
    ldy #1
    rts
rkt_knight_f: .byte $10, $50, $90, $f0

; Zombie walk speed -> A lo, Y hi (bank4 $52A8); one in four walks fast.
rkt_zombie_v:
    jsr oz_random
    and #3
    cmp #1                      ; C clear (0): the fast list, rows 4-7
    lda #0
    bcs :+
    lda #4
:
    ora rk_row
    tay
    lda rkt_zombie_f,y
    pha
    lda rkt_zombie_i,y
    tay
    pla
    rts
rkt_zombie_f: .byte $d0, $10, $30, $80, $a0, $b0, $c0, $00
rkt_zombie_i: .byte $00, $01, $01, $01, $01, $01, $01, $02

; Red Arremer fire timer, Y = 0-7 (bank4 $4BBA).
rkt_arr_fire:
    jsr rkt_y8
    lda rkt_arr_fire_t,y
    rts
rkt_arr_fire_t:
    .byte 90, 100, 220, 130, 160, 180, 200, 120
    .byte 86, 94, 191, 65, 226, 74, 154, 188
    .byte 50, 64, 120, 41, 90, 100, 130, 88
    .byte 40, 52, 86, 30, 70, 80, 100, 65

; Red Arremer fly count, Y = 0-5 (bank4 $4C01: rows 2-3 use a second list).
rkt_arr_flyt:
    lda rk_row
    cmp #2
    bcc :+
    lda rkt_arr_flyt2,y
    rts
:
    lda rkt_arr_flyt1,y
    rts
rkt_arr_flyt1: .byte 10, 20, 30, 40, 50, 60
rkt_arr_flyt2: .byte 10, 15, 20, 30, 25, 40

; Red Arremer power-up count x32 ($B61C).
rkt_arr_pow:
    jsr rkt_half
    lda rkt_arr_pow_t,y
    rts
rkt_arr_pow_t: .byte 50, 48, 40, 38, 30, 28, 18, 10

; Y = row * 2 + power (ob_var).
rkt_y2p:
    lda rk_row
    asl a
    ora ob_var,x
    tay
    rts

; A = |dx|; compares with the distance band's lower edge ($B810). Keeps A.
rkt_arr_lo:
    pha
    jsr rkt_y2p
    pla
    cmp rkt_arr_lo_t,y
    rts
rkt_arr_lo_t: .byte 48, 40, 32, 24, 16, 12, 12, 12

; A = |dx|, Y = power; C set when past the dodge threshold ($B742).
rkt_arr_dth:
    pha
    jsr rkt_y2p
    pla
    cmp rkt_arr_dth_t,y
    rts
rkt_arr_dth_t: .byte 85, 77, 73, 69, 61, 49, 33, 25

; Unicorn attack interval (bank4 $4F23): a random entry of the row's list.
rkt_uni_t1:
    jsr oz_random
    and #15
    tay
    lda rk_row
    asl a
    asl a
    asl a
    asl a
    sta z:oz_t0
    tya
    ora z:oz_t0
    tay
    lda rkt_uni_t,y
    rts
rkt_uni_t:
    .byte 44, 62, 32, 71, 86, 54, 72, 35, 64, 22, 47, 68, 56, 84, 67, 87
    .byte 52, 64, 28, 74, 42, 32, 54, 65, 94, 56, 22, 86, 86, 47, 72, 64
    .byte 42, 24, 62, 43, 26, 12, 44, 26, 26, 22, 12, 44, 56, 42, 28, 23
    .byte 22, 43, 16, 24, 16, 32, 14, 36, 16, 32, 12, 34, 46, 12, 38, 32
