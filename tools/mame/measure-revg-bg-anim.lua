-- MAME 0.289, makaimurg. Finds background animation in one section: a BG cell rewritten with a
-- new value while the scroll is unchanged (tile animation), and palette entries rewritten with
-- new values during play (colour cycling). REVG_ANIM_SECTION, REVG_ANIM_PAGE (hex, optional),
-- REVG_ANIM_FRAMES (default 2400). The player walks right and jumps, invulnerable ($AD).
local machine = manager.machine
local cpu = machine.devices[":maincpu"]
local mem = cpu.spaces.program
local section = tonumber(os.getenv("REVG_ANIM_SECTION") or "0")
local page = os.getenv("REVG_ANIM_PAGE") and tonumber(os.getenv("REVG_ANIM_PAGE"), 16)
local frames = tonumber(os.getenv("REVG_ANIM_FRAMES") or "2400")
local still = os.getenv("REVG_ANIM_STILL") == "1"

local function field(port, mask)
    for _, item in pairs(machine.ioport.ports[port].fields) do
        if item.mask == mask then return item end
    end
end
local coin, start = field(":SYSTEM", 0x40), field(":SYSTEM", 0x01)
local right, jump = field(":P1", 0x01), field(":P1", 0x20)
local frame, selected, playing_at = 0, false, nil
local entry = 0x6cee + 4 * section
if page then
    revg_anim_page = mem:install_read_tap(entry, entry + 1, "start page", function(address)
        if not selected or cpu.state.PC.value ~= 0x6d39 then return end
        if address == entry then return 0x40 + (page >> 8) end
        return page & 0xff
    end)
end

local scroll = { [0x3b08] = 0, [0x3b09] = 0, [0x3b0a] = 0, [0x3b0b] = 0 }
revg_anim_scroll = mem:install_write_tap(0x3b08, 0x3b0b, "scroll", function(a, v) scroll[a] = v end)
local function in_play()
    return mem:read_u8(0x05) == 1 and mem:read_u8(0x08) == 1 and mem:read_u8(0x0b) == 1 and mem:read_u8(0x0e) == 0
end
local function skey() return scroll[0x3b08] | scroll[0x3b09] << 8 | scroll[0x3b0a] << 16 | scroll[0x3b0b] << 24 end

local last = {}        -- address -> {scroll, value}
local anim = {}        -- address -> {count, values}
revg_anim_bg = mem:install_write_tap(0x2800, 0x2fff, "bg", function(a, v)
    if not playing_at or not in_play() then last[a] = nil return end
    local s = skey()
    local l = last[a]
    if l and l[1] == s and l[2] ~= v then
        local e = anim[a] or { 0, {} }
        e[1] = e[1] + 1
        e[2][v] = true
        e[2][l[2]] = true
        anim[a] = e
    end
    last[a] = { s, v }
end)
local pal, palchg = {}, {}
-- REVG_ANIM_MARK=<hex entries, comma separated> paints those palette entries white and saves
-- anim-<section>-<frame>.png every REVG_ANIM_SNAP frames (default 300), to show where they are.
local mark = {}
for e in (os.getenv("REVG_ANIM_MARK") or ""):gmatch("[^,]+") do mark[tonumber(e, 16)] = true end
local snap_every = tonumber(os.getenv("REVG_ANIM_SNAP") or "300")
-- REVG_ANIM_TRACE=<hex entries> prints every write to them: trace,<frame>,<address>,<value>.
local trace = {}
for e in (os.getenv("REVG_ANIM_TRACE") or ""):gmatch("[^,]+") do trace[tonumber(e, 16)] = true end
revg_anim_pal = mem:install_write_tap(0x3800, 0x39ff, "palette", function(a, v)
    if mark[a & 0xff] then return 0xff end
    if trace[a & 0xff] and playing_at then print(string.format("trace,%d,%04x,%02x", frame - playing_at, a, v)) end
    if not playing_at or frame - playing_at < 120 or not in_play() then pal[a] = v return end
    if pal[a] ~= nil and pal[a] ~= v then
        local e = palchg[a] or { 0, {} }
        e[1] = e[1] + 1
        e[2][v] = true
        palchg[a] = e
    end
    pal[a] = v
end)

local function keys(t) local r = {} for k in pairs(t) do r[#r + 1] = string.format("%02x", k) end table.sort(r) return table.concat(r, " ") end

revg_anim_frame = emu.add_machine_frame_notifier(function()
    frame = frame + 1
    coin:set_value(frame >= 400 and frame < 404 and 1 or 0)
    start:set_value(frame >= 500 and frame < 504 and 1 or 0)
    if not selected and mem:read_u8(0x05) == 1 and mem:read_u8(0x08) == 1
        and mem:read_u8(0x0b) == 0 and mem:read_u8(0x0e) == 0 then
        selected = true
        mem:write_u8(0x72, section)
    end
    if selected and not playing_at and mem:read_u8(0x05) == 1 and mem:read_u8(0x08) == 1
        and mem:read_u8(0x0b) == 1 and mem:read_u8(0x0e) == 0 then playing_at = frame end
    if playing_at then
        local t = frame - playing_at
        mem:write_u8(0xad, 0x20)
        if next(mark) and t % snap_every == 0 then
            machine.screens[":screen"]:snapshot(string.format("anim-%d-%04d.png", section, t))
        end
        right:set_value(still and 0 or 1)
        jump:set_value(not still and t % 48 < 4 and 1 or 0)
        if t >= frames then
            local n = 0
            for a, e in pairs(anim) do
                if e[1] >= 3 then n = n + 1
                    if n <= 40 then print(string.format("bganim,section=%d,addr=%04x,changes=%d,values=%s", section, a, e[1], keys(e[2]))) end
                end
            end
            print(string.format("bganim_total,section=%d,cells=%d", section, n))
            local m = 0
            for a, e in pairs(palchg) do m = m + 1
                if m <= 40 then print(string.format("palanim,section=%d,addr=%04x,changes=%d,values=%s", section, a, e[1], keys(e[2]))) end
            end
            print(string.format("palanim_total,section=%d,entries=%d,end_x=%d", section, m, mem:read_u8(0x0506) << 8 | mem:read_u8(0x0507)))
            machine:exit()
        end
    end
    assert(frame < 3000 + frames, "Play did not start")
end)
