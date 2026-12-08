; At most one 16-pixel column becomes visible per frame at 1 px/frame.
; Vertical mirroring gives a 32-metatile ring across $2000 and $2400.

.segment "ZEROPAGE"
camera_low: .res 1
camera_high: .res 1
column_pending: .res 1
terrain_frame: .res 1
render_pending: .res 1
world_column: .res 1
tile_address_low: .res 1
tile_address_high: .res 1
attribute_address: .res 1
attribute_value: .res 1
column_first_row: .res 1

.segment "BSS"
column_tiles: .res 30
column_right_tiles: .res 30

.segment "CODE"
toggle_scene:
    jsr blank_display
    lda scene
.if PRG_ROM_UNITS = 32
    cmp #title_scene
    beq show_sound_screen
    cmp #stage_view_scene
    beq show_sound_screen
    cmp #option_scene
    beq show_title_screen_entry
    cmp #sound_test_scene
    bne :+
    lda opt_return_to
    beq show_sound_screen
    lda #0
    sta opt_return_to
    jmp show_option_screen_blanked
:
    cmp #sprite_view_scene
    beq show_sound_screen
    ldx arcade_mode
    bne show_title_screen_entry
    cmp #0
.endif
    bne show_sound_screen
    lda #1
    sta scene
    jsr draw_terrain
    jmp enable_terrain
.if PRG_ROM_UNITS = 32
show_title_screen_entry:
    jmp show_title_screen
.endif

blank_display:
    jsr wait_terrain_frame
    sei
    lda #0
    sta $f000
    sta $2001
    sta $2000
    sta render_pending
.ifdef REVG_STAGE1
    sta revg_bg_active
    sta fe_map_active
    sta fe_end_active
.endif
    lda #$80
    sta $e000           ; Restore left/right nametables for the other scenes.
    jmp stop_shot_sound

show_sound_screen:
    lda #0
    jsr select_bank0    ; Previews and horizontal play use the original terrain.
    sta scene
.if PRG_ROM_UNITS = 32
    jsr call_bank8_audio_init
    lda #0
    sta campaign_stage
    sta arcade_mode
    sta mode
    sta channel
    sta phrase
    sta frames
.ifdef REVG_STAGE1
    sta game_paused
    sta demo_active
    sta demo_finish
    sta death_timer
    sta death_timer+1
.endif
    lda #1
    jsr select_bank1
    lda #2
    jsr select_bank2
.endif
    jsr draw_screen
enable_static_screen:
    jsr enable_screen
    lda #0
    sta terrain_frame
    lda #$80
    sta $2000
    rts

.ifdef REVG_STAGE1
; Enable Makai Map with fixed top HUD/text (rows 0..15), scrolling bottom panorama
; (rows 16..27 via VRC7a scanline IRQ at scanline 127), and 8x16 Arthur pin sprite.
enable_map_screen:
    bit $2002
    jsr restore_hud_view        ; $2000 = $A0 (8x16 sprites + NMI), $2005 = 0, 0
    lda #0
    sta terrain_frame
    cli                         ; Enable VRC7a raster split IRQ
:
    lda terrain_frame
    beq :-
    lda #0
    sta terrain_frame
    lda #$1e                    ; Enable BG + sprites
    sta $2001
    rts
.endif

enable_terrain:
    lda scene
    cmp #2
    beq enable_hud_terrain
    cmp #4
    beq enable_hud_terrain
    jsr enable_screen
    lda #0
    sta terrain_frame
    jmp apply_camera
enable_hud_terrain:
    ; The NMI starts the HUD split ($F000) at the top of each frame. Waiting on $2002
    ; clears the vertical blank flag before the NMI is on, so that frame had no NMI and
    ; showed no split. Turn the NMI on first and show the screen from inside its vertical
    ; blank, so the first frame already has the split.
    bit $2002
    jsr apply_camera    ; The split position, the HUD view and the NMI on.
    lda #0
    sta terrain_frame
:
    lda terrain_frame
    beq :-
    lda #0
    sta terrain_frame
    lda scene
    cmp #2
    beq enable_hud_sprites
    lda #$18            ; Match the clipped left edge of the two-axis camera.
    jmp enable_terrain_sprites
enable_hud_sprites:
    lda #$1e
enable_terrain_sprites:
    sta $2001
    cli
terrain_enabled:
    rts

draw_terrain:
    lda #0
    sta camera_low
    sta camera_high
    sta world_column
    jsr load_terrain_palette
fill_ring:
    jsr prepare_column
    lda #4
    jsr upload_column
    inc world_column
    lda world_column
    cmp #32
    bne fill_ring
    lda #0
    sta $2000
    rts

load_terrain_palette:
    lda #$3f
    sta $2006
    lda #0
    sta $2006
    ldx #0
:
    lda terrain_colors,x
    sta $2007
    inx
    cpx #16
    bne :-
    rts

; Prepare new tiles before waiting for VBlank. The existing column stays
; resident until its replacement is about to enter the viewport.
; A: 0 = still, 1 = right, 2 = left.
step_camera:
    ldx #0
    stx column_pending
    cmp #2
    beq move_left
    cmp #1
    bne stationary
    lda camera_high
    cmp stage_cam_x_max_hi
    beq stationary
    inc camera_low
    bne :+
    inc camera_high
:
    lda camera_low
    and #15
    cmp #1
    bne stationary
    jsr camera_metatile
    clc
    adc #16
    jmp load_column
move_left:
    lda camera_low
    bne :+
    lda camera_high
    beq stationary
    dec camera_high
:
    dec camera_low
    lda camera_low
    and #15
    cmp #15
    bne stationary
    jsr camera_metatile
load_column:
    sta world_column
    jsr prepare_column
    inc column_pending
stationary:
    rts

camera_metatile:
    lda camera_high
    asl a
    asl a
    asl a
    asl a
    sta world_column
    lda camera_low
    lsr a
    lsr a
    lsr a
    lsr a
    ora world_column
    rts

prepare_column:
    lda world_column
    and #16
    lsr a
    lsr a
    ora #$20
    sta tile_address_high
    lda world_column
    and #15
    asl a
    sta tile_address_low
    lsr a
    lsr a
    ora #$c0
    sta attribute_address

    ; Both neighbors in each 32-pixel attribute cell use the same palette.
    lda #$ff
    sta map_cached_col
    lda stage_col_pal_ptr
    sta map_ptr
    lda stage_col_pal_ptr+1
    sta map_ptr+1
    ldy world_column
    lda (map_ptr),y
    tay
    lda terrain_palette_full,y
    sta attribute_value
    lda world_column
    jsr set_map_col_ptr
    ldy #0
    ldx #0
:
    tya
    pha
    lda (map_ptr),y
    asl a
    asl a
    tay
    lda terrain_metatiles,y
    sta column_tiles,x
    lda terrain_metatiles+1,y
    sta column_right_tiles,x
    inx
    lda terrain_metatiles+2,y
    sta column_tiles,x
    lda terrain_metatiles+3,y
    sta column_right_tiles,x
    inx
    pla
    tay
    iny
    cpx #30
    bne :-
    jmp decorate_column

decorate_column:
    ldy world_column
    cpy #lantern_column
    beq stage_scenery
    cpy #carving_column
    bne column_decorated
stage_scenery:
    ldx #scenery_first_row
:
    txa
    ldy world_column
    jsr scenery_tile
    bcc :+
    sta column_tiles,x
    sta column_right_tiles,x
:
    inx
    cpx #carving_row+1
    bne :--
column_decorated:
    rts

; With rendering enabled this routine runs only in VBlank. In gameplay,
; skip the four HUD rows and their attribute byte in both nametables.
; A selects increment-by-32 and retains the current NMI enable bit.
upload_column:
    ldx #0
    stx column_first_row
    cmp #$84
    bne set_column_control
    ldx scene
    cpx #2
    bne set_column_control
    ldx #hud_rows
    stx column_first_row
    lda tile_address_low
    ora #hud_rows*32
    sta tile_address_low
    lda attribute_address
    ora #8
    sta attribute_address
    lda #$a4
set_column_control:
    sta $2000
    lda tile_address_high
    sta $2006
    lda tile_address_low
    sta $2006
    jsr write_tiles
    lda tile_address_high
    sta $2006
    lda tile_address_low
    ora #1
    sta $2006
    jsr write_right_tiles
    lda tile_address_high
    ora #3
    tay
    lda attribute_address
    tax
:
    sty $2006
    stx $2006
    lda attribute_value
    sta $2007
    txa
    clc
    adc #8
    tax
    bcc :-
    rts

write_tiles:
    ldx column_first_row
:
    lda column_tiles,x
    sta $2007
    inx
    cpx #30
    bne :-
    rts

write_right_tiles:
    ldx column_first_row
:
    lda column_right_tiles,x
    sta $2007
    inx
    cpx #30
    bne :-
    rts

apply_camera:
    ldx scene
    cpx #2
    beq reset_hud_scroll
    cpx #4
    beq reset_hud_scroll
    lda camera_high
    and #1
    ora #$80
    sta $2000
    lda camera_low
    sta $2005
    lda #0
    sta $2005
    rts

reset_hud_scroll:
    lda camera_high
    and #1
    asl a
    asl a
    sta split_address_high
    lda #hud_y
    cpx #4
    bne @split_y_ready
    clc
    adc pan_y
    bcs @split_y_wrap
    cmp #240
    bcc @split_y_no_wrap
@split_y_wrap:
    sec
    sbc #240
    ldy z:pan_y_page
    iny
    jmp @split_y_nt
@split_y_no_wrap:
    ldy z:pan_y_page
@split_y_nt:
    pha
    tya
    and #1
    asl a
    asl a
    asl a
    ora split_address_high
    sta split_address_high
    pla
@split_y_ready:
    sta split_y
    lsr a
    lsr a
    lsr a
    lsr a
    lsr a
    lsr a
    ora split_address_high
    sta split_address_high
    lda split_y
    and #$38
    asl a
    asl a
    sta split_address_low
    lda camera_low
    sta split_x
    lsr a
    lsr a
    lsr a
    ora split_address_low
    sta split_address_low
restore_hud_view:
.ifdef REVG_STAGE1
    lda hud_nt_hi
    and #$08                    ; $20 -> 0, $28 -> 8
    lsr a
    lsr a                       ; 0 ($2000) or 2 ($2800)
    ora #$a0
.else
    lda #$a0            ; Nametable 0, 8x16 sprites, NMI enabled.
.endif
    sta $2000
    lda #0
    sta $2005
    sta $2005
    rts

wait_terrain_frame:
    lda terrain_frame
    beq wait_terrain_frame
    lda #0
    sta terrain_frame
    rts

; Publish only after preparing all VRAM and OAM data. Main keeps the
; buffers intact until the NMI acknowledges the entire transfer.
submit_frame:
.if PRG_ROM_UNITS = 32
    lda #0
    sta in_play_step
.endif
    lda #1
    sta render_pending
:
    lda render_pending
    bne :-
    sta terrain_frame
    rts

terrain_nmi:
    pha
    lda scene
    cmp #2
    beq @arm_irq
    cmp #4
.ifdef REVG_STAGE1
    beq @arm_irq
    lda fe_map_active
    beq @no_irq
    ; Delay 12 cycles (+36 PPU dots) so hud_irq's final $2006 write lands cleanly in
    ; scanline 127 HBlank (dots ~280..295), well past dot 256 (Y++) and before dot 320.
    nop
    nop
    nop
    nop
    nop
    nop
.else
    bne @no_irq                 ; Fall through on scene 4: a taken branch delays the HUD split
.endif
@arm_irq:
    lda #2              ; One IRQ in scanline mode, then disable on ack.
    sta $f000
@no_irq:
    inc terrain_frame
    lda render_pending
    bne nmi_commit
    ; A repeated frame still needs the fixed HUD view above the raster split.
.ifdef REVG_STAGE1
    lda fe_map_active
    beq @chk_play_hud
    lda #0
    sta $2003
    lda #>sprites
    sta $4014           ; Upload blinking Arthur pin OAM sprite during VBlank
    jsr restore_hud_view
    jmp nmi_done
@chk_play_hud:
.endif
    lda scene
    cmp #2
    beq nmi_keep_hud
    cmp #4
    bne nmi_done
nmi_keep_hud:
    jsr restore_hud_view
.if PRG_ROM_UNITS = 32
    lda in_play_step
    beq nmi_done
    txa
    pha
    tya
    pha
    jsr nmi_audio_tick
    pla
    tay
    pla
    tax
.endif
    jmp nmi_done
nmi_commit:
    txa
    pha
    tya
    pha
    jsr commit_frame
    lda #0
    sta render_pending
    pla
    tay
    pla
    tax
nmi_done:
    pla
    rti
