-- Stage 7: which way Arthur faces and shoots against Astaroth. As measured in the arcade
-- (REVISION G in MAME), a shot thrown standing, walking or in the air goes toward him even
-- with the stick held away; crouching, Arthur can turn away and shoots that way.
-- The shot must always go the way the sprite faces.
local SCENE, STAGE, PX, FEET, LEFT = 0x07, 0x14, 0x4c, 0x4e, 0x50
local OPT_STAGE, OPT_INV = 0x38e, 0x38d
local OB_KIND, OB_XL, OB_XH = 0x699b, 0x6a27, 0x6a3b
local PS_ACTIVE, PS_VX = 0x6026, 0x6035
local PLAY, ASTAROTH = 4, 10

local CASES = {       -- name, presses {first, last, button} ("away" = from him), shot: 1 toward, -1 away
    {"stand, hold away", {{10, 40, "away"}, {20, 22, "b"}, {36, 38, "b"}}, 1},
    {"walk away, fire at once", {{10, 30, "away"}, {11, 13, "b"}}, 1},
    {"jump, hold away", {{10, 12, "a"}, {14, 45, "away"}, {22, 24, "b"}, {38, 40, "b"}}, 1},
    {"crouch, jump, hold away", {{6, 20, "down"}, {12, 14, "a"}, {22, 45, "away"}, {26, 28, "b"}}, 1},
    {"crouch, turn away", {{6, 40, "down"}, {12, 40, "away"}, {25, 27, "b"}}, -1},
    {"crouch, turn away, stand up", {{6, 24, "down"}, {12, 40, "away"}, {30, 32, "b"}}, 1},
}
local frame, t, n, side, input, seen = 0, -1, 1, 1, {}, 0
local was, fails = {}, 0

local function read(a) return emu.read(a, emu.memType.nesMemory) end
local function write(a, v) emu.write(a, v, emu.memType.nesMemory) end
local function word(lo, hi) return read(lo) + 256 * read(hi) end

emu.addEventCallback(function() emu.setInput(input, 0) end, emu.eventType.inputPolled)
emu.addEventCallback(function()
    frame, input = frame + 1, {}
    if frame > 4000 then print("FAIL: timed out"); emu.stop(1) return end
    if frame < 128 then return end
    if read(SCENE) ~= PLAY or read(STAGE) ~= 7 then
        write(OPT_STAGE, 7); write(OPT_INV, 1)
        if frame % 40 == 0 then input = {start = true} end
        return
    end
    local boss
    for i = 0, 19 do if read(OB_KIND + i) == ASTAROTH then boss = i end end
    if not boss then return end
    local bx = word(OB_XL + boss, OB_XH + boss)
    t = t + 1
    if t == 0 then
        write(PX, math.min(bx - 56 * side, 240)); write(PX + 1, 0); seen = 0
    end
    local px, left = word(PX, PX + 1), read(LEFT)
    local toward = bx > px and 0 or 1
    for i = 0, 2 do
        local a = read(PS_ACTIVE + i)
        if a ~= 0 and (was[i] or 0) == 0 then
            seen = seen + 1
            local dir = read(PS_VX + i) >= 128 and 1 or 0
            local ok = dir == left and (dir == toward) == (CASES[n][3] == 1)
            if not ok then fails = fails + 1 end
            print(string.format("%s %s, boss on the %s: shot %s, sprite %s", ok and "ok  " or "BAD ",
                CASES[n][1], toward == 0 and "right" or "left", dir == toward and "toward" or "AWAY",
                left == toward and "toward" or "AWAY"))
        end
        was[i] = a
    end
    for _, p in ipairs(CASES[n][2]) do
        if t >= p[1] and t <= p[2] then
            input[p[3] == "away" and (side == 1 and "left" or "right") or p[3]] = true
        end
    end
    if t == 110 then
        if seen == 0 then fails = fails + 1; print("BAD  " .. CASES[n][1] .. ": no shot") end
        t, n = -1, n + 1
        if n > #CASES then
            n, side = 1, side - 2
            if side < -1 then
                print(fails == 0 and "PASS: shots follow Arthur's facing against Astaroth" or "FAIL: " .. fails)
                emu.stop(fails == 0 and 0 or 1)
            end
        end
    end
end, emu.eventType.endFrame)
