-- tlou_infected.lua : stealth-aware infected AI (Runner / Clicker / Bloater).
-- The enemy type comes from the entity name prefix: "Runner 1", "Clicker 2", "Bloater 1".
--
-- Perception : vision cone + line of sight (raycast), hearing (footsteps / sprinting / gunshots),
--              awareness meter that fills while the player is visible.
-- States     : patrol -> suspicious -> investigate -> chase -> attack -> search -> patrol
-- Squad      : alerts are shared through hela.set_global so nearby infected join the hunt.
-- Movement   : steering with obstacle probes (raycasts) and smooth turning.
-- HUD        : publishes "tlou_threat" (0 hidden, 1 suspicious, 2 hunted) and damage direction.

local TYPES = {
    Runner  = { hp = 60,  patrol = 1.1, chase = 4.0, dmg = 12, range = 1.5, windup = 0.40, cd = 1.0,
                sight = 22, fov = 110, hear = 1.0, give_up = 7, lose = 40 },
    Clicker = { hp = 90,  patrol = 0.8, chase = 3.2, dmg = 28, range = 1.6, windup = 0.55, cd = 1.5,
                sight = 5,  fov = 70,  hear = 2.4, give_up = 10, lose = 45 },
    Bloater = { hp = 260, patrol = 0.7, chase = 2.2, dmg = 38, range = 2.0, windup = 0.80, cd = 2.0,
                sight = 15, fov = 100, hear = 1.2, give_up = 12, lose = 55 },
}

local cfg
local state = "patrol"
local awareness = 0
local home_x, home_y, home_z
local fx, fz = 0, 1               -- current facing
local wp = {}
local wp_i = 1
local pause_t = 0
local target_x, target_z = 0, 0   -- investigate / search focus
local search_t = 0
local lose_t = 0
local attack_t = -1
local attack_cd = 0
local stagger_t = 0
local step_t = 0
local dead = false
local alert_seen = 0
local report_t = 0
local last_report = -1

local EYE = 1.6
local PLAYER_EYE = 1.2

local function dist2(ax, az, bx, bz)
    return math.sqrt((ax - bx) ^ 2 + (az - bz) ^ 2)
end

local function type_of(name)
    for key, c in pairs(TYPES) do
        if string.sub(name, 1, #key) == key then return c, key end
    end
    return TYPES.Runner, "Runner"
end

-- turn the facing vector toward (dx,dz) at a limited rate and face that way
local function turn_toward(self, dx, dz, rate, dt)
    local len = math.sqrt(dx * dx + dz * dz)
    if len < 1e-4 then return end
    dx, dz = dx / len, dz / len
    local cur = math.atan(fx, fz)
    local want = math.atan(dx, dz)
    local diff = want - cur
    while diff > math.pi do diff = diff - 2 * math.pi end
    while diff < -math.pi do diff = diff + 2 * math.pi end
    local step = rate * dt
    if diff > step then diff = step elseif diff < -step then diff = -step end
    local a = cur + diff
    fx, fz = math.sin(a), math.cos(a)
    local x, y, z = self:get_position()
    self:look_at(x + fx, y, z + fz)
end

local function blocked(x, y, z, dx, dz, d)
    local e, hx, hy, hz, hd = hela.raycast(x + dx * 0.5, y + 0.9, z + dz * 0.5, dx, 0, dz, d)
    if not e then return false end
    if e:get_name() == "ThirdPersonPlayer" then return false end
    return hd and hd < d
end

-- move toward (tx,tz) with obstacle avoidance; returns remaining distance
local function move_to(self, tx, tz, speed, dt)
    local x, y, z = self:get_position()
    local dx, dz = tx - x, tz - z
    local len = math.sqrt(dx * dx + dz * dz)
    if len < 0.05 then return 0 end
    dx, dz = dx / len, dz / len
    local base = math.atan(dx, dz)
    local chosen
    for _, off in ipairs({ 0, 0.6, -0.6, 1.2, -1.2, 1.9, -1.9 }) do
        local a = base + off
        local sx, sz = math.sin(a), math.cos(a)
        if not blocked(x, y, z, sx, sz, 1.4) then
            chosen = { sx, sz }
            break
        end
    end
    if not chosen then return len end
    turn_toward(self, chosen[1], chosen[2], 6.0, dt)
    -- only walk once roughly facing the way we are going
    local facing = fx * chosen[1] + fz * chosen[2]
    local k = facing > 0.3 and 1.0 or 0.25
    self:set_position(x + chosen[1] * speed * k * dt, y, z + chosen[2] * speed * k * dt)
    step_t = step_t - dt * speed
    if step_t <= 0 then
        step_t = 2.2
        hela.play_sound("assets/audio/footsteps/concrete" .. (math.random() > 0.5 and "2" or "") .. ".wav", 0.35, x, y, z)
    end
    return len
end

local function in_view(self, px, pz)
    local x, y, z = self:get_position()
    local dx, dz = px - x, pz - z
    local d = math.sqrt(dx * dx + dz * dz)
    if d > cfg.sight or d < 1e-3 then return false, d end
    local dot = (dx * fx + dz * fz) / d
    local half = math.rad(cfg.fov * 0.5)
    if dot < math.cos(half) and d > 2.2 then return false, d end   -- very close: noticed regardless of angle
    -- line of sight from the eye toward the player
    local py = select(2, hela.player_position())
    local ex, ey, ez = x + fx * 0.6, y + EYE, z + fz * 0.6
    local tx, ty, tz = px, py + PLAYER_EYE, pz
    local ddx, ddy, ddz = tx - ex, ty - ey, tz - ez
    local dl = math.sqrt(ddx * ddx + ddy * ddy + ddz * ddz)
    local e, hx, hy, hz, hd = hela.raycast(ex, ey, ez, ddx / dl, ddy / dl, ddz / dl, dl)
    if e and hd and hd < dl - 0.7 and e:get_name() ~= "ThirdPersonPlayer" then
        return false, d
    end
    return true, d
end

local function noise_radius()
    local vx, vy, vz = hela.player_velocity()
    local speed = math.sqrt((vx or 0) ^ 2 + (vz or 0) ^ 2)
    local r = 1.5
    if speed > 6.0 then r = 16 elseif speed > 3.2 then r = 7 elseif speed > 0.5 then r = 3 end
    if hela.weapons_enabled() and hela.mouse_down(0) then r = 55 end   -- gunfire is loud
    return r
end

local function build_patrol()
    wp = {}
    for i = 1, 4 do
        local a = math.random() * 6.283
        local r = 3 + math.random() * 5
        wp[i] = { home_x + math.cos(a) * r, home_z + math.sin(a) * r }
    end
    wp_i = 1
end

local function set_state(s)
    state = s
end

function OnStart(self)
    cfg = type_of(self:get_name())
    home_x, home_y, home_z = self:get_position()
    self:set_max_health(cfg.hp)
    self:set_health(cfg.hp)
    state = "patrol"
    awareness = 0
    dead = false
    attack_t, attack_cd, stagger_t = -1, 0, 0
    alert_seen = 0
    local a = math.random() * 6.283
    fx, fz = math.sin(a), math.cos(a)
    build_patrol()
end

local function publish(self)
    local lvl = 0
    if state == "chase" or state == "attack" then lvl = 2
    elseif state == "suspicious" or state == "investigate" or state == "search" then lvl = 1 end
    hela.set_global("tlou_thr_" .. self:get_name(), lvl)
end

function OnUpdate(self, dt)
    if dead then return end
    local px, py, pz = hela.player_position()
    if not px then return end
    local x, y, z = self:get_position()
    attack_cd = attack_cd - dt
    stagger_t = stagger_t - dt

    -- squad alert from another infected
    local alert_t = hela.get_global("tlou_alert_t", -1)
    if alert_t > alert_seen then
        alert_seen = alert_t
        local ax, az = hela.get_global("tlou_alert_x", 0), hela.get_global("tlou_alert_z", 0)
        if state == "patrol" and dist2(x, z, ax, az) < 30 then
            target_x, target_z = ax, az
            set_state("investigate")
        end
    end

    if stagger_t > 0 then publish(self) return end   -- flinching from a hit

    -- perception
    local visible, d = in_view(self, px, pz)
    local heard = d <= noise_radius() * cfg.hear
    if visible then
        -- closer = faster detection
        local rate = (1.6 + (cfg.sight - math.min(d, cfg.sight)) / cfg.sight * 2.4)
        awareness = math.min(1.0, awareness + rate * dt)
        target_x, target_z = px, pz
    elseif heard then
        awareness = math.min(1.0, awareness + 0.7 * dt)
        target_x, target_z = px, pz
    else
        awareness = math.max(0.0, awareness - 0.18 * dt)
    end

    if state == "patrol" then
        local w = wp[wp_i]
        if pause_t > 0 then
            pause_t = pause_t - dt
            -- look around while idling
            turn_toward(self, fx + math.sin(hela.time() * 0.8) * 0.4, fz + math.cos(hela.time() * 0.8) * 0.4, 1.0, dt)
        else
            local rem = move_to(self, w[1], w[2], cfg.patrol, dt)
            if rem < 0.8 then
                wp_i = wp_i % #wp + 1
                pause_t = 1.5 + math.random() * 3
            end
        end
        if awareness > 0.25 then set_state("suspicious") end

    elseif state == "suspicious" then
        turn_toward(self, target_x - x, target_z - z, 3.0, dt)
        if awareness >= 1.0 then
            set_state("chase")
            lose_t = 0
            hela.camera_shake(0.35)
            hela.set_global("tlou_alert_x", px)
            hela.set_global("tlou_alert_z", pz)
            hela.set_global("tlou_alert_t", hela.time())
        elseif awareness < 0.1 then
            set_state("patrol")
        elseif awareness > 0.55 and not visible then
            set_state("investigate")
        end

    elseif state == "investigate" then
        local rem = move_to(self, target_x, target_z, cfg.patrol * 1.9, dt)
        if awareness >= 1.0 then
            set_state("chase")
            lose_t = 0
        elseif rem < 1.2 then
            set_state("search")
            search_t = cfg.give_up
        end

    elseif state == "chase" then
        if visible or heard then
            lose_t = 0
            target_x, target_z = px, pz
        else
            lose_t = lose_t + dt
        end
        if d > cfg.lose or lose_t > 6 then
            set_state("search")
            search_t = cfg.give_up
        elseif d <= cfg.range then
            set_state("attack")
            attack_t = cfg.windup
        else
            move_to(self, target_x, target_z, cfg.chase, dt)
        end

    elseif state == "attack" then
        turn_toward(self, px - x, pz - z, 9.0, dt)
        attack_t = attack_t - dt
        if attack_t <= 0 then
            if d <= cfg.range + 0.6 and attack_cd <= 0 then
                attack_cd = cfg.cd
                local player = hela.find("ThirdPersonPlayer")
                if player and player:is_valid() then player:damage(cfg.dmg) end
                hela.camera_shake(0.7)
                hela.spawn_sparks(px, py + 1.2, pz, 8, 0.7, 0.05, 0.05)
                hela.play_sound("assets/audio/weapons/hitmarker.wav", 0.8)
                hela.set_global("tlou_hit_x", x)
                hela.set_global("tlou_hit_z", z)
                hela.set_global("tlou_hit_t", hela.time())
            end
            set_state("chase")
        end

    elseif state == "search" then
        search_t = search_t - dt
        -- sweep around the last known position
        local a = hela.time() * 0.9
        move_to(self, target_x + math.cos(a) * 3.0, target_z + math.sin(a) * 3.0, cfg.patrol * 1.2, dt)
        if awareness > 0.25 then
            set_state("suspicious")
        elseif search_t <= 0 then
            set_state("patrol")
            home_x, home_z = x, z
            build_patrol()
        end
    end

    -- throttled HUD publish
    report_t = report_t - dt
    if report_t <= 0 then
        report_t = 0.25
        publish(self)
    end
end

function OnDamage(self, amount, health)
    if dead then return end
    local x, y, z = self:get_position()
    hela.spawn_sparks(x, y + 1.3, z, 10, 0.75, 0.08, 0.08)
    if health <= 0 then
        dead = true
        hela.set_global("tlou_thr_" .. self:get_name(), 0)
        hela.set_global("tlou_kills", hela.get_global("tlou_kills", 0) + 1)
        hela.spawn_sparks(x, y + 0.6, z, 20, 0.6, 0.02, 0.02)
        self:destroy()
        return
    end
    -- getting shot alerts the infected and the pack nearby
    stagger_t = 0.35
    awareness = 1.0
    local px, py, pz = hela.player_position()
    if px then
        target_x, target_z = px, pz
        hela.set_global("tlou_alert_x", px)
        hela.set_global("tlou_alert_z", pz)
        hela.set_global("tlou_alert_t", hela.time())
    end
    if state ~= "attack" then set_state("chase") end
    lose_t = 0
end
