-- Cancel rapid fire: a direction tap ends the shot pose ($9259) and a B press made while
-- the pose still had more than 5 updates left throws on the update after the cancel.
-- Without the tap, the same press is forgotten. Landing and (FC only) crouching or
-- standing up end the pose too. Input frames are relative to the first B.
local SCENE, PLAYER_STATE, RAFT_X = 0x07, 0x6010, 0x6042
local SHOTS, ZOMBIE_COUNT = 0x6026, 0x6077
local ENEMY_KIND, ENEMY_FLAGS = 0x699b, 0x6b8f

local cpu = emu.memType.nesMemory
local function read(address) return emu.read(address, cpu) end
local function write(address, value) emu.write(address, value, cpu) end

local function set(list)
    local t = {}
    for _, v in ipairs(list) do t[v] = true end
    return t
end

local trials = {
    -- B with the start of the tap: the cancel lands two updates later and the press throws.
    {name = "press with tap", b = set{0, 3}, right = set{3, 4}, expected = {0, 5}},
    -- B two updates after the throw (pose 13): remembered for four updates across the cancel.
    {name = "early press", b = set{0, 2}, right = set{3, 4}, expected = {0, 5}},
    -- The same press without a tap is forgotten, as before.
    {name = "no tap", b = set{0, 3}, right = set{}, expected = {0}},
    -- Tap between throws: all three lances in 8 updates instead of 20.
    {name = "rhythm", b = set{0, 4, 8}, right = set{2, 3, 6, 7}, expected = {0, 4, 8}},
    -- Landing ($9544) cancels too: a straight-up jump at -30 lands 36 updates later, and
    -- the press at pose 12 throws on the update after.
    {name = "landing", a = set{-30}, b = set{0, 3}, right = set{}, expected = {0, 7}},
    -- FC only: crouching (down held two updates) and standing up (down let go) end the
    -- pose too: a crouch throw on update 2 and a standing one on update 4.
    {name = "crouch toggle", b = set{0, 2, 4}, down = set{1, 2}, right = set{}, expected = {0, 2, 4}},
    -- Up while already standing is not a cancel.
    {name = "up while standing", b = set{0, 3}, up = set{1, 2}, right = set{}, expected = {0}},
}
local frame, trial, firstInputFrame = 0, 1, nil
local input, thrown = {}, {}
local function reject(message)
    print(string.format("FAIL cancel fire %s: %s (throws %s)", trials[trial].name, message,
        table.concat(thrown, ",")))
    emu.stop(1)
end

emu.addEventCallback(function() emu.setInput(input, 0) end, emu.eventType.inputPolled)
emu.addMemoryCallback(function(_, value)
    if firstInputFrame and value == 4 then thrown[#thrown + 1] = frame end
end, emu.callbackType.write, SHOTS, SHOTS + 2, cpu)

emu.addEventCallback(function()
    frame = frame + 1
    input = {}
    if frame >= 2000 then reject("timed out") return end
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
    input.b = current.b[elapsed] or false
    input.right = current.right[elapsed] or false
    input.a = current.a ~= nil and current.a[elapsed] or false
    input.down = current.down ~= nil and current.down[elapsed] or false
    input.up = current.up ~= nil and current.up[elapsed] or false
    if elapsed < 115 then return end

    if #thrown ~= #current.expected then reject("wrong number of shots") return end
    for i, expected in ipairs(current.expected) do
        if thrown[i] - thrown[1] ~= expected then reject("wrong shot timing") return end
    end
    trial = trial + 1
    if trial > #trials then
        print("PASS: a direction tap cancels the shot pose and fires the remembered press")
        emu.stop(0)
        return
    end
    thrown = {}
    firstInputFrame = frame + 40
end, emu.eventType.endFrame)
