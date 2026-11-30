-- Fill the three lance slots before a buffered press. The first lance is
-- reclaimed at the end of update 49, after the player couldn't throw yet.
local SCENE, PLAYER_STATE, RAFT_X = 0x07, 0x6010, 0x6042
local SHOTS, ZOMBIE_COUNT = 0x6026, 0x6077
local ENEMY_KIND, ENEMY_FLAGS = 0x699b, 0x6b8f

local cpu = emu.memType.nesMemory
local function read(address) return emu.read(address, cpu) end
local function write(address, value) emu.write(address, value, cpu) end

local trials = {
    {earlyPress = 46, expected = {0, 10, 29, 50}}, -- Release on the last eligible update.
    {earlyPress = 45, expected = {0, 10, 29}},     -- The slot opens after the request expires.
}
local frame, trial, firstInputFrame = 0, 1, nil
local input, thrown = {}, {}
local function reject(message)
    print(string.format("FAIL shot buffer trial %d: %s (throws %s)", trial, message, table.concat(thrown, ",")))
    emu.stop(1)
end

emu.addEventCallback(function() emu.setInput(input, 0) end, emu.eventType.inputPolled)
emu.addMemoryCallback(function(_, value)
    if firstInputFrame and value == 4 then thrown[#thrown + 1] = frame end
end, emu.callbackType.write, SHOTS, SHOTS + 2, cpu)

emu.addEventCallback(function()
    frame = frame + 1
    input = {}
    if frame >= 500 then reject("timed out") return end
    if frame == 128 then input = {start = true, right = true} end
    if read(SCENE) ~= 4 then return end

    -- Give the lances their full range by removing collisions with enemies.
    write(ZOMBIE_COUNT, 2)
    for slot = 0, 19 do
        write(ENEMY_KIND + slot, 0)
        write(ENEMY_FLAGS + slot, 0)
    end
    if not firstInputFrame then
        if read(PLAYER_STATE) ~= 0 or read(RAFT_X) == 0 then return end
        firstInputFrame = frame + 12
    end

    local current = trials[trial]
    local elapsed = frame - firstInputFrame
    input.b = elapsed == 0 or elapsed == 10 or elapsed == 29 or elapsed == 39 or elapsed == current.earlyPress
    if elapsed < 115 then return end

    if #thrown ~= #current.expected then reject("wrong number of shots") return end
    for i, expected in ipairs(current.expected) do
        if thrown[i] - thrown[1] ~= expected then reject("wrong shot timing") return end
    end
    trial = trial + 1
    if trial > #trials then
        print("PASS: shot buffer waits for a free slot and expires after four updates")
        emu.stop(0)
        return
    end
    thrown = {}
    firstInputFrame = frame + 12
end, emu.eventType.endFrame)
