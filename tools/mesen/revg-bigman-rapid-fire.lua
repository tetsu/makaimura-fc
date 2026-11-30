-- Stage 2 Big Man, starting 40 px away and tapping B every nine frames.
-- Only the initial player position is set directly. HP, armor, the enemy AI,
-- and all shots then run through the normal game update.
local SCENE, STAGE = 0x07, 0x14
local CAMERA_X, PAN_X = 0x25, 0x30
local PLAYER_X, PLAYER_FEET, PLAYER_LEFT = 0x4c, 0x4e, 0x50
local ARMOR, WEAPON, PLAYER_Y_HI = 0x6011, 0x601a, 0x60ac
local SHOTS = 0x6026
local ENEMY_KIND, ENEMY_X_LO, ENEMY_X_HI = 0x699b, 0x6a27, 0x6a3b
local ENEMY_Y_LO, ENEMY_Y_HI, ENEMY_HP = 0x6a63, 0x6a77, 0x6b67
local PLAY, BIG_MAN, EXPLOSION = 4, 3, 11

local cpu = emu.memType.nesMemory
local function read(address) return emu.read(address, cpu) end
local function write(address, value) emu.write(address, value, cpu) end
local function putPosition(low, high, value)
    write(low, value & 255)
    write(high, value >> 8)
end

local menu = {
    [128] = {down = true}, [136] = {start = true},  -- Open OPTION.
    [150] = {down = true}, [158] = {right = true},  -- STAGE 2.
    [166] = {b = true}, [178] = {right = true, start = true},
}
local frame, playFrame, enemy, startFrame = 0, nil, nil, nil
local input, shots = {}, {}
local function check(condition, message)
    if condition then return true end
    print(string.format("FAIL frame=%d: %s", frame, message))
    emu.stop(1)
    return false
end

emu.addEventCallback(function() emu.setInput(input, 0) end, emu.eventType.inputPolled)
emu.addMemoryCallback(function(_, value)
    if startFrame and value == 4 then shots[#shots + 1] = frame - startFrame end
end, emu.callbackType.write, SHOTS, SHOTS + 2, cpu)

emu.addEventCallback(function()
    frame = frame + 1
    input = menu[frame] or {}
    if not check(frame < 450, "Stage 2 Big Man duel timed out") then return end

    if not playFrame then
        if read(SCENE) == PLAY and read(STAGE) == 2 then playFrame = frame end
        return
    end
    if frame == playFrame + 15 then
        putPosition(PLAYER_X, PLAYER_X + 1, 1680)
        putPosition(PLAYER_FEET, PLAYER_Y_HI, 432)
        putPosition(CAMERA_X, CAMERA_X + 1, 1536)
        putPosition(PAN_X, PAN_X + 1, 1536)
    elseif frame > playFrame + 15 and not enemy then
        for slot = 0, 19 do
            local y = read(ENEMY_Y_LO + slot) + 256 * read(ENEMY_Y_HI + slot)
            if read(ENEMY_KIND + slot) == BIG_MAN and y == 80 then
                local x = read(ENEMY_X_LO + slot) + 256 * read(ENEMY_X_HI + slot)
                putPosition(PLAYER_X, PLAYER_X + 1, x - 40)
                write(PLAYER_LEFT, 0)
                if not check(read(ENEMY_HP + slot) == 9 and read(ARMOR) == 2 and read(WEAPON) == 0,
                    "expected a full-health Big Man and an armored player with the lance") then return end
                enemy, startFrame = slot, frame + 1
                break
            end
        end
        return
    end

    if not startFrame then return end
    if not check(read(ARMOR) == 2, "Big Man hit the player during rapid fire") then return end
    input.b = (frame - startFrame) % 9 == 0
    if read(ENEMY_KIND + enemy) ~= EXPLOSION then return end

    if not check(#shots == 10, "expected ten successful throws") then return end
    for i = 2, #shots do
        if not check(shots[i] - shots[i - 1] >= 10, "throws are closer than ten frames") then return end
    end
    print(string.format("PASS: Stage 2 Big Man defeated with armor after %d frames (%s)",
        frame - startFrame, table.concat(shots, ",")))
    emu.stop(0)
end, emu.eventType.endFrame)
