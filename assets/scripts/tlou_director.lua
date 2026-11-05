-- tlou_director.lua : game flow + full in-game HUD (compass, health, objective marker, threat meter,
-- damage direction, low-health vignette, inventory, kill counter, death / win screens).
-- Attach to the "Game Director" entity.

local SUPPLIES = { "Ammo Box", "Canned Food", "Water Jug", "Fuel Can" }
local ENEMIES = { "Runner 1", "Runner 2", "Clicker 1", "Clicker 2", "Bloater 1" }

local stage, collected, win, dead_timer = 1, 0, false, nil
local intro, hurt_flash, last_hp = 9, 0, 100
local hit_seen = -1
local hit_ang = 0
local hit_show = 0
local inventory_bandages = 0
local obj_text = ""
local cache_t = 0
local threat = 0
local kills = 0

local function find_valid(name)
    local e = hela.find(name)
    if e and e:is_valid() then return e end
    return nil
end

local function norm180(a)
    while a > 180 do a = a - 360 end
    while a < -180 do a = a + 360 end
    return a
end

-- world bearing (degrees, 0 = north / -Z, 90 = east / +X)
local function bearing(dx, dz)
    return math.deg(math.atan(dx, -dz))
end

local function objective_target()
    if stage == 1 then
        local px, _, pz = hela.player_position()
        local best, bx, bz, bd = nil, 0, 0, 1e9
        for _, n in ipairs(SUPPLIES) do
            local e = find_valid(n)
            if e then
                local x, _, z = e:get_position()
                local d = (x - px) ^ 2 + (z - pz) ^ 2
                if d < bd then bd, bx, bz, best = d, x, z, n end
            end
        end
        return bx, bz, best
    elseif stage == 2 then
        local e = find_valid("Keycard")
        if e then local x, _, z = e:get_position() return x, z, "Keycard" end
    elseif stage == 3 then
        local e = find_valid("Checkpoint Gate")
        if e then local x, _, z = e:get_position() return x, z, "Checkpoint Gate" end
    elseif stage == 4 then
        local e = find_valid("Extraction Zone")
        if e then local x, _, z = e:get_position() return x, z, "Extraction" end
    end
    return nil
end

function OnStart(self)
    stage, collected, win, dead_timer = 1, 0, false, nil
    intro, hurt_flash, last_hp = 9, 0, 100
    hit_seen, hit_show, kills = -1, 0, 0
    hela.save_data("tlou_keycard", 0)
    hela.save_data("tlou_gate_open", 0)
    hela.set_weapons_enabled(true)
    hela.set_objective("Scavenge supplies (0/" .. #SUPPLIES .. ")")
end

local function count_supplies()
    local n = 0
    for _, name in ipairs(SUPPLIES) do
        if not find_valid(name) then n = n + 1 end
    end
    return n
end

local function update_stage()
    collected = count_supplies()
    if stage == 1 then
        obj_text = "Scavenge supplies  " .. collected .. "/" .. #SUPPLIES
        if collected >= #SUPPLIES then
            stage = 2
            hela.notify("Supplies secured. Find the checkpoint keycard in the west apartment block.", 5)
        end
    elseif stage == 2 then
        obj_text = "Find the checkpoint keycard"
        if hela.load_data("tlou_keycard", 0) == 1 then
            stage = 3
            hela.notify("Keycard found. Head north to the checkpoint gate.", 5)
        end
    elseif stage == 3 then
        obj_text = "Open the checkpoint gate"
        if hela.load_data("tlou_gate_open", 0) == 1 then
            stage = 4
            hela.notify("The way out is open. Reach the extraction point.", 5)
        end
    elseif stage == 4 then
        obj_text = "Reach the extraction point"
    end
end

-- ------------------------------------------------------------ HUD pieces
local function draw_compass(heading, tx, tz, px, pz)
    local cx, w = 0.5, 0.36
    local span = 120.0   -- degrees visible across the strip
    hela.ui_panel(cx - w / 2, 0.022, w, 0.046, "", 0.02, 0.025, 0.03, 0.55)
    local labels = { [0] = "N", [45] = "NE", [90] = "E", [135] = "SE", [180] = "S", [225] = "SW", [270] = "W", [315] = "NW" }
    for deg = 0, 345, 15 do
        local rel = norm180(deg - heading)
        if math.abs(rel) < span / 2 - 4 then
            local sx = cx + rel / span * w
            local lab = labels[deg]
            if lab then
                hela.ui_text(sx - 0.004 * #lab, 0.032, lab, 0.95, 0.93, 0.85, 1.0)
            else
                hela.ui_text(sx - 0.002, 0.037, "|", 0.65, 0.65, 0.62, 0.7)
            end
        end
    end
    -- centre marker
    hela.ui_text(cx - 0.004, 0.012, "v", 1.0, 0.85, 0.3, 1.0)
    -- objective marker
    if tx then
        local rel = norm180(bearing(tx - px, tz - pz) - heading)
        local clamped = math.max(-span / 2 + 4, math.min(span / 2 - 4, rel))
        local sx = cx + clamped / span * w
        hela.ui_text(sx - 0.004, 0.034, "<>", 1.0, 0.8, 0.2, 1.0)
        local dist = math.sqrt((tx - px) ^ 2 + (tz - pz) ^ 2)
        hela.ui_text(cx - 0.012, 0.074, string.format("%dm", math.floor(dist)), 1.0, 0.85, 0.4, 0.9)
    end
end

local function draw_health(hp, maxhp)
    local frac = math.max(0, math.min(1, hp / maxhp))
    local r, g, b = 0.9, 0.9, 0.85
    if frac < 0.5 then r, g, b = 0.95, 0.65, 0.2 end
    if frac < 0.25 then r, g, b = 0.9, 0.15, 0.12 end
    hela.ui_panel(0.025, 0.915, 0.19, 0.055, "", 0.02, 0.025, 0.03, 0.5)
    hela.ui_text(0.032, 0.922, "HEALTH", 0.7, 0.72, 0.7, 0.9)
    hela.ui_bar(0.032, 0.945, 0.175, 0.014, frac, "", r, g, b)
    hela.ui_text(0.178, 0.922, string.format("%d", math.max(0, math.floor(hp))), r, g, b, 1.0)
end

local function draw_inventory()
    hela.ui_panel(0.80, 0.80, 0.175, 0.17, "SUPPLIES", 0.02, 0.025, 0.03, 0.5)
    local y = 0.835
    for _, n in ipairs(SUPPLIES) do
        local got = not find_valid(n)
        hela.ui_text(0.81, y, (got and "[x] " or "[ ] ") .. n, got and 0.55 or 0.9, got and 0.9 or 0.9, got and 0.55 or 0.85, 0.95)
        y = y + 0.026
    end
    local keycard = hela.load_data("tlou_keycard", 0) == 1
    hela.ui_text(0.81, y, (keycard and "[x] " or "[ ] ") .. "Keycard", keycard and 0.55 or 0.9, keycard and 0.9 or 0.9, keycard and 0.55 or 0.85, 0.95)
end

local function draw_threat(level)
    local text, r, g, b = "HIDDEN", 0.6, 0.85, 0.6
    if level == 1 then text, r, g, b = "SUSPICIOUS", 0.95, 0.8, 0.25
    elseif level == 2 then text, r, g, b = "HUNTED", 0.95, 0.2, 0.15 end
    hela.ui_text(0.5 - 0.0045 * #text, 0.095, text, r, g, b, 1.0)
end

local function draw_crosshair(level)
    local r, g, b = 0.95, 0.95, 0.9
    if level == 2 then r, g, b = 1.0, 0.3, 0.25 end
    hela.ui_text(0.5 - 0.003, 0.5 - 0.012, "+", r, g, b, 0.85)
end

local function draw_damage(heading, now)
    -- directional hit indicator: red marker on the screen edge toward the attacker
    if hit_show > 0 then
        local a = math.max(0, hit_show / 1.3)
        local rel = math.rad(norm180(hit_ang - heading))   -- 0 = in front
        local sx = 0.5 + math.sin(rel) * 0.16
        local sy = 0.5 - math.cos(rel) * 0.21
        hela.ui_text(sx - 0.006, sy - 0.012, "(!)", 1.0, 0.1, 0.05, a)
    end
    if hurt_flash > 0 then
        local a = math.min(0.5, hurt_flash * 0.9)
        hela.ui_panel(0, 0, 1, 0.025, "", 0.7, 0.0, 0.0, a)
        hela.ui_panel(0, 0.975, 1, 0.025, "", 0.7, 0.0, 0.0, a)
        hela.ui_panel(0, 0, 0.012, 1, "", 0.7, 0.0, 0.0, a)
        hela.ui_panel(0.988, 0, 0.012, 1, "", 0.7, 0.0, 0.0, a)
    end
end

local function draw_low_health(hp, maxhp, t)
    local frac = hp / maxhp
    if frac < 0.35 and hp > 0 then
        local pulse = 0.18 + 0.12 * math.sin(t * (6 + (0.35 - frac) * 20))
        hela.ui_panel(0, 0, 1, 0.05, "", 0.55, 0.0, 0.0, pulse)
        hela.ui_panel(0, 0.95, 1, 0.05, "", 0.55, 0.0, 0.0, pulse)
        hela.ui_panel(0, 0, 0.03, 1, "", 0.55, 0.0, 0.0, pulse)
        hela.ui_panel(0.97, 0, 0.03, 1, "", 0.55, 0.0, 0.0, pulse)
    end
end

function OnUpdate(self, dt)
    local now = hela.time()
    local px, py, pz = hela.player_position()
    if not px then return end
    local player = hela.find("ThirdPersonPlayer")

    update_stage()

    -- player vitals
    local hp, maxhp = 100, 100
    if player and player:is_valid() then
        hp = player:get_health()
        maxhp = player:get_max_health()
    end
    if hp < last_hp - 0.5 then hurt_flash = 0.9 end
    last_hp = hp
    hurt_flash = math.max(0, hurt_flash - dt)

    -- shared enemy state (in-memory blackboard, cheap)
    threat = 0
    for _, n in ipairs(ENEMIES) do
        local t = hela.get_global("tlou_thr_" .. n, 0)
        if t > threat then threat = t end
    end
    kills = hela.get_global("tlou_kills", 0)
    local hit_t = hela.get_global("tlou_hit_t", -1)
    if hit_t > hit_seen then
        hit_seen = hit_t
        hit_show = 1.3
        local hx, hz = hela.get_global("tlou_hit_x", px), hela.get_global("tlou_hit_z", pz)
        hit_ang = bearing(hx - px, hz - pz)
    end
    hit_show = math.max(0, hit_show - dt)

    -- win check
    if stage == 4 and not win then
        local ex = find_valid("Extraction Zone")
        if ex then
            local x, _, z = ex:get_position()
            if (px - x) ^ 2 + (pz - z) ^ 2 < 25 then win = true end
        end
    end

    -- camera heading
    local fx, fy, fz = hela.camera_forward()
    local heading = bearing(fx or 0, fz or -1)
    local tx, tz = objective_target()

    -- ---------------------------------------------------- draw HUD
    draw_compass(heading, tx, tz, px, pz)
    draw_threat(threat)
    draw_crosshair(threat)
    draw_health(hp, maxhp)
    draw_inventory()
    draw_damage(heading, now)
    draw_low_health(hp, maxhp, now)

    -- objective card (top-left)
    hela.ui_panel(0.025, 0.04, 0.22, 0.075, "OBJECTIVE", 0.02, 0.025, 0.03, 0.5)
    hela.ui_text(0.032, 0.078, obj_text, 0.95, 0.9, 0.7, 1.0)
    if kills > 0 then
        hela.ui_text(0.032, 0.103, "Infected down: " .. math.floor(kills), 0.75, 0.75, 0.72, 0.9)
    end

    if intro > 0 then
        intro = intro - dt
        hela.ui_banner("QUARANTINE ZONE 14", "Day 19.  Find a way out.  Stay quiet - they hear everything.", 0.85, 0.85, 0.8)
    end

    -- death / win
    if hp <= 0 and not dead_timer then dead_timer = 4.5 end
    if dead_timer then
        dead_timer = dead_timer - dt
        hela.ui_panel(0, 0, 1, 1, "", 0.0, 0.0, 0.0, math.min(0.85, (4.5 - dead_timer) * 0.5))
        hela.ui_banner("YOU DIED", "Restarting from the beginning...", 0.8, 0.1, 0.1)
        if dead_timer <= 0 then
            hela.load_scene("assets/scenes/tlou_quarantine_zone.hela")
        end
    end
    if win then
        hela.ui_panel(0, 0, 1, 1, "", 0.0, 0.0, 0.0, 0.6)
        hela.ui_banner("YOU MADE IT OUT", string.format("Infected down: %d   -   Demo complete", math.floor(kills)), 0.95, 0.85, 0.5)
    end
end
