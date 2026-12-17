-- The JUMP option: the three values on the Option screen, then in Stage 1 how many times
-- Arthur can jump in mid-air with each, from a jump and from a fall off an edge.
local SCENE, FEET, FEET_HI = 0x07, 0x4e, 0x60ac
local AP_STATE, AP_INVULN, JUMP_PHASE, OPT_JUMP = 0x6010, 0x6012, 0x60e9, 0x7035
local TITLE, PLAY, OPTION = 7, 4, 14
local NAMES = {[0] = "NORMAL", "DOUBLE", "INFINITE"}
local WANT = {[0] = 0, 1, 3}          -- air jumps from three presses in the air

local frame, t, phase, mode, input = 0, 0, "boot", 0, {}
local jumps, lastPhase, shown = 0, 0, {}

local function read(a) return emu.read(a, emu.memType.nesMemory) end
local function write(a, v) emu.write(a, v, emu.memType.nesMemory) end
local function check(c, m)
    if c then return true end
    print(string.format("FAIL frame=%d phase=%s mode=%s: %s", frame, phase, NAMES[mode], m))
    emu.stop(1)
    return false
end
local function go(p) phase, t = p, 0 end
local function rowText()
    local s = ""
    for i = 0, 7 do s = s .. string.format("%02x", emu.read(0x1f4 + i, emu.memType.nesNametableRam)) end
    return s
end
emu.addEventCallback(function() emu.setInput(input, 0) end, emu.eventType.inputPolled)
emu.addEventCallback(function()
    frame, t, input = frame + 1, t + 1, {}
    if not check(frame < 3000, "timed out") then return end
    if phase == "boot" then
        if frame == 128 then go("open") end
    elseif phase == "open" then
        if t == 2 then input = {down = true} end
        if t == 8 then input = {start = true} end
        if t == 24 then
            if not check(read(SCENE) == OPTION and read(OPT_JUMP) == 0, "Option opens with NORMAL") then return end
            go("row")
        end
    elseif phase == "row" then          -- six rows down to JUMP, then through the values
        if t <= 24 and t % 4 == 2 then input = {down = true} end
        if t == 30 then shown[0] = rowText(); input = {right = true} end
        if t == 36 then shown[1] = rowText(); input = {right = true} end
        if t == 42 then shown[2] = rowText(); input = {right = true} end
        if t == 48 then
            if not check(read(OPT_JUMP) == 0 and rowText() == shown[0], "Right wraps to NORMAL") then return end
            input = {left = true}
        end
        if t == 54 then
            if not check(read(OPT_JUMP) == 2 and rowText() == shown[2], "Left wraps to INFINITE") then return end
            if not check(shown[0] ~= shown[1] and shown[1] ~= shown[2], "each value has its name") then return end
            input = {right = true}
        end
        if t == 60 then input = {b = true} end
        if t == 72 then
            if not check(read(SCENE) == TITLE, "B returns to the title") then return end
            go("start")
        end
    elseif phase == "start" then
        if t == 2 then input = {right = true, start = true} end
        if t == 60 then
            if not check(read(SCENE) == PLAY and read(AP_STATE) == 0, "Stage 1 starts") then return end
            go("jump")
        end
    elseif phase == "jump" or phase == "fall" then
        write(OPT_JUMP, mode); write(AP_INVULN, 30)
        if t == 1 then jumps, lastPhase = 0, 0 end
        if t == 4 then
            if phase == "jump" then input = {a = true} else write(FEET, 100) end
        end
        local p = read(JUMP_PHASE)
        -- A mid-air jump turns the fall (2) back into a rise (1).
        if read(AP_STATE) == 1 and lastPhase == 2 and p == 1 then jumps = jumps + 1 end
        lastPhase = p
        -- Three presses, each after the rise has ended and before the landing.
        local base = phase == "jump" and 28 or 12
        if t == base or t == base + 26 or t == base + 52 then input = {a = true} end
        if t == 160 then
            if not check(read(AP_STATE) == 0, "Arthur is back on the ground") then return end
            print(string.format("%s %s: %d air jumps", phase, NAMES[mode], jumps))
            local want = WANT[mode]
            if mode == 2 and not check(jumps >= 2, "INFINITE jumps again and again") then return end
            if mode < 2 and not check(jumps == want, "expected " .. want .. " air jumps, got " .. jumps) then return end
            if phase == "jump" then go("fall")
            elseif mode < 2 then mode = mode + 1; go("jump")
            else print("PASS: JUMP option NORMAL / DOUBLE / INFINITE (frame " .. frame .. ")"); emu.stop(0) end
        end
    end
end, emu.eventType.endFrame)
