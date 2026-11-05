-- yaksha_director.lua : YAKSHA HOLLOW - game director.
-- Attach to the 'Game Director' entity.
-- Stage chain:
--   1) Kindle the three Sun Braziers (Anura / Beta / Gamma)
--   2) Cleanse the Yaksha Vanguard (4 kills: Husk 1, Husk 2, Hunter 1, Brute 1)
--   3) Claim the Relic of Dawn (Vessagiri Library)
--   4) Pass through the Night Gate (needs the Relic; the gate opens on [E])
-- Full HUD: compass + objective marker, health, threat meter, kills, timer, inventory,
-- damage direction, low-health vignette, death / win screens.

local BRAZIERS = { { key = "anura", tag = "Sun Brazier Anura" },
                   { key = "beta",  tag = "Sun Brazier Beta"  },
                   { key = "gamma", tag = "Sun Brazier Gamma" } }
local VANGUARD = { "Husk 1", "Husk 2", "Hunter 1", "Brute 1" }
local ALL_NAMED = { "Husk 1", "Husk 2", "Husk 3", "Hunter 1", "Hunter 2", "Brute 1" }

local stage, win, dead_timer = 1, false, nil
local start_time, intro = nil, 8
local kills, hurt_flash, last_hp = 0, 0, 100
local hit_seen, hit_ang, hit_show = -1, 0, 0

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

local function braziers_lit()
    local n = 0
    for _, b in ipairs(BRAZIERS) do
        if hela.get_global("yak_braz_" .. b.key, 0) == 1 then n = n + 1 end
    end
    return n
end

local function objective_target(stage)
    if stage == 1 then
        local px, _, pz = hela.player_position()
        local best, bx, bz, bd = nil, 0, 0, 1e9
        for _, b in ipairs(BRAZIERS) do
            if hela.get_global("yak_braz_" .. b.key, 0) == 0 then
                local e = find_valid(b.tag)
                if e then
                    local x, _, z = e:get_position()
                    local d = (x - px) ^ 2 + (z - pz) ^ 2
                    if d < bd then bd, bx, bz, best = d, x, z, b.tag end
                end
            end
        end
        return bx, bz, best
    elseif stage == 2 then
        -- point at the nearest living vanguard member
        local px, _, pz = hela.player_position()
        local best, bx, bz, bd = nil, 0, 0, 1e9
        for _, n in ipairs(VANGUARD) do
            local e = find_valid(n)
            if e then
                local x, _, z = e:get_position()
                local d = (x - px) ^ 2 + (z - pz) ^ 2
                if d < bd then bd, bx, bz, best = d, x, z, n end
            end
        end
        return bx, bz, best
    elseif stage == 3 then
        local e = find_valid("Relic of Dawn")
        if e then local x, _, z = e:get_position() return x, z, "Relic of Dawn" end
    elseif stage == 4 then
        local e = find_valid("Night Gate")
        if e then local x, _, z = e:get_position() return x, z, "Night Gate" end
    end
    return nil
end

function OnStart(self)
    stage, win, dead_timer = 1, false, nil
    start_time, intro = hela.time(), 8
    kills, hurt_flash, last_hp = 0, 0, 100
    hit_seen, hit_show = -1, 0
    hela.set_weapons_enabled(true)
    hela.set_objective("Kindle the Three Sun Braziers")
end

local function update_stage()
    if stage == 1 then
        if braziers_lit() >= 3 then
            stage = 2
            hela.notify("The sun answers. Cleanse the Yaksha Vanguard.", 5)
            hela.set_objective("Cleanse the Yaksha Vanguard")
        end
    elseif stage == 2 then
        if kills >= 4 then
            stage = 3
            hela.notify("The vanguard breaks. The Relic calls to you.", 5)
            hela.set_objective("Claim the Relic of Dawn")
        end
    elseif stage == 3 then
        if hela.get_global("yak_relic", 0) == 1 then
            stage = 4
            hela.notify("The Relic burns. Reach the Night Gate.", 5)
            hela.set_objective("Pass through the Night Gate")
        end
    end
end

-- ------------------------------------------------------------ HUD pieces
local function draw_compass(heading, tx, tz, px, pz)
    local cx, w = 0.5, 0.36
    local span = 120.0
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
    hela.ui_text(cx - 0.004, 0.012, "v", 1.0, 0.85, 0.3, 1.0)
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
    local r, g, b = 0.92, 0.72, 0.25
    if frac < 0.5 then r, g, b = 0.95, 0.65, 0.2 end
    if frac < 0.25 then r, g, b = 0.9, 0.15, 0.12 end
    hela.ui_panel(0.025, 0.915, 0.19, 0.055, "", 0.02, 0.025, 0.03, 0.5)
    hela.ui_text(0.032, 0.922, "HEALTH", 0.7, 0.72, 0.7, 0.9)
    hela.ui_bar(0.032, 0.945, 0.175, 0.014, frac, "", r, g, b)
    hela.ui_text(0.178, 0.922, string.format("%d", math.max(0, math.floor(hp))), r, g, b, 1.0)
end

local function draw_inventory(collected)
    hela.ui_panel(0.80, 0.78, 0.175, 0.21, "THE SUN ORDER", 0.02, 0.025, 0.03, 0.5)
    local y = 0.815
    for _, b in ipairs(BRAZIERS) do
        local got = hela.get_global("yak_braz_" .. b.key, 0) == 1
        hela.ui_text(0.81, y, (got and "[x] " or "[ ] ") .. "Sun Brazier", got and 0.55 or 0.9, got and 0.9 or 0.85, got and 0.55 or 0.6, 0.95)
        y = y + 0.026
    end
    local relic = hela.get_global("yak_relic", 0) == 1
    hela.ui_text(0.81, y, (relic and "[x] " or "[ ] ") .. "Relic of Dawn", relic and 0.55 or 1.0, relic and 0.9 or 0.85, relic and 0.55 or 0.35, 0.95)
end

local function draw_threat(level)
    local text, r, g, b = "HIDDEN", 0.6, 0.85, 0.6
    if level == 1 then text, r, g, b = "WATCHED", 0.95, 0.8, 0.25
    elseif level == 2 then text, r, g, b = "HUNTED", 0.95, 0.2, 0.15 end
    hela.ui_text(0.5 - 0.0045 * #text, 0.095, text, r, g, b, 1.0)
end

local function draw_crosshair(level)
    local r, g, b = 0.95, 0.95, 0.9
    if level == 2 then r, g, b = 1.0, 0.3, 0.25 end
    hela.ui_text(0.5 - 0.003, 0.5 - 0.012, "+", r, g, b, 0.85)
end

local function draw_damage(heading, now)
    if hit_show > 0 then
        local a = math.max(0, hit_show / 1.3)
        local rel = math.rad(norm180(hit_ang - heading))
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

    kills = hela.get_global("yak_kills", 0)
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

    -- shared yaksha state
    local threat = 0
    for _, n in ipairs(ALL_NAMED) do
        local t = hela.get_global("yak_thr_" .. n, 0)
        if t > threat then threat = t end
    end
    local hit_t = hela.get_global("yak_hit_t", -1)
    if hit_t > hit_seen then
        hit_seen = hit_t
        hit_show = 1.3
        local hx, hz = hela.get_global("yak_hit_x", px), hela.get_global("yak_hit_z", pz)
        hit_ang = bearing(hx - px, hz - pz)
    end
    hit_show = math.max(0, hit_show - dt)

    -- win check: inside the Night Gate (gate already opened by yaksha_gate.lua)
    if stage == 4 and not win then
        if (px - 0) ^ 2 + (pz - (-44)) ^ 2 < 22.5 then win = true end
    end

    local fx, fy, fz = hela.camera_forward()
    local heading = bearing(fx or 0, fz or -1)
    local tx, tz = objective_target(stage)

    -- ------------------------------------------------------- draw HUD
    draw_compass(heading, tx, tz, px, pz)
    draw_threat(threat)
    draw_crosshair(threat)
    draw_health(hp, maxhp)
    draw_inventory()
    draw_damage(heading, now)
    draw_low_health(hp, maxhp, now)

    -- objective card (top-left)
    local obj_text
    if stage == 1 then
        obj_text = string.format("Kindle the Three Sun Braziers  %d/3", braziers_lit())
    elseif stage == 2 then
        obj_text = string.format("Cleanse the Yaksha Vanguard  %d/4", math.min(kills, 4))
    elseif stage == 3 then
        obj_text = "Claim the Relic of Dawn"
    else
        obj_text = "Pass through the Night Gate"
    end
    hela.ui_panel(0.025, 0.04, 0.24, 0.075, "OBJECTIVE", 0.02, 0.025, 0.03, 0.5)
    hela.ui_text(0.032, 0.078, obj_text, 0.98, 0.88, 0.55, 1.0)
    local elapsed = start_time and (now - start_time) or 0
    if stage > 2 or kills > 0 then
        hela.ui_text(0.032, 0.103, string.format("Yaksha felled: %d   -   %s%d:%02d", math.floor(kills), "",
            math.floor(elapsed / 60), math.floor(elapsed % 60)), 0.75, 0.75, 0.72, 0.9)
    end

    if intro > 0 then
        intro = intro - dt
        hela.ui_banner("YAKSHA HOLLOW", "Kindle the sun. Cleanse the hollow.  -  Night is falling over Mahasaya.", 0.98, 0.85, 0.35)
    end

    -- death / win
    if hp <= 0 and not dead_timer then dead_timer = 4.5 end
    if dead_timer then
        dead_timer = dead_timer - dt
        hela.ui_panel(0, 0, 1, 1, "", 0.0, 0.0, 0.0, math.min(0.85, (4.5 - dead_timer) * 0.5))
        hela.ui_banner("THE SUN HAS SET", "The hollow keeps its guardian...", 0.8, 0.12, 0.08)
        if dead_timer <= 0 then
            hela.load_scene("assets/scenes/yaksha_hollow.hela")
        end
    end
    if win then
        local elapsed2 = start_time and (now - start_time) or 0
        local best = hela.load_data("yak_best_time", 99999)
        if elapsed2 > 0 and elapsed2 < best then
            hela.save_data("yak_best_time", elapsed2)
            best = elapsed2
        end
        hela.ui_panel(0, 0, 1, 1, "", 0.0, 0.0, 0.0, 0.6)
        hela.ui_banner("DAWN COMES TO THE HOLLOW",
            string.format("Time %d:%02d   -   Yaksha felled %d   -   Best %d:%02d",
                math.floor(elapsed2 / 60), math.floor(elapsed2 % 60), math.floor(kills),
                math.floor(best / 60), math.floor(best % 60)), 0.98, 0.85, 0.4)
    end
end
