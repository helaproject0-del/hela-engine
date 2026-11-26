import os

with open('tools/build_smart_alien_ai.py', 'r') as f:
    text = f.read()

# 1. Add resolveObstacles
target1 = """local function alienLookAt(self, tx, ty, tz)
    local wx, wy, wz = self:get_position()
    local dx = tx - wx
    local dz = tz - wz
    local len = math.sqrt(dx * dx + dz * dz)
    if len > 0.0001 then
        local yaw = math.atan(dx, dz) * (180.0 / 3.1415926535) + 180.0
        self:set_rotation(0.0, yaw, 0.0)
    end
end"""

rep1 = target1 + """

local function resolveObstacles(nx, ny, nz)
    -- 1. Central Bio-Reactor Core Column (Deck 1 Atrium: X=2.0, Z=0.0, 2m x 2m)
    -- Enforce 1.45m clearance radius (1.0m half-extent + 0.45m creature radius)
    if ny > -1.0 and ny < 3.2 then
        local rx, rz = 2.0, 0.0
        local half = 1.45
        local dx = nx - rx
        local dz = nz - rz
        if math.abs(dx) < half and math.abs(dz) < half then
            local ox = half - math.abs(dx)
            local oz = half - math.abs(dz)
            if ox < oz then
                nx = rx + (dx >= 0 and half or -half)
            else
                nz = rz + (dz >= 0 and half or -half)
            end
        end
    end

    -- 2. Spine Corridor West Bulkhead (X = -10.0, Deck 1)
    -- Wall spans Z in [-15, 15] with doorways at Z = -10.0, 2.0, 12.0 (width ~2.2m)
    if ny > -1.0 and ny < 3.2 and math.abs(nx - (-10.0)) < 0.52 then
        local inDoor0 = (nz >= -11.15 and nz <= -8.85)
        local inDoor1 = (nz >= 0.85 and nz <= 3.15)
        local inDoor2 = (nz >= 10.85 and nz <= 13.15)
        if not (inDoor0 or inDoor1 or inDoor2) then
            nx = (nx > -10.0) and -9.48 or -10.52
        end
    end

    -- 3. Spine Corridor East Bulkhead (X = -4.0, Deck 1)
    -- Wall spans Z in [-15, 15] with doorways at Z = -10.0, wide arch at Z = 0.0, and Z = 10.0
    if ny > -1.0 and ny < 3.2 and math.abs(nx - (-4.0)) < 0.52 then
        local inDoor0 = (nz >= -11.15 and nz <= -8.85)
        local inArch  = (nz >= -2.25 and nz <= 2.25)
        local inDoor2 = (nz >= 8.85 and nz <= 11.15)
        if not (inDoor0 or inArch or inDoor2) then
            nx = (nx > -4.0) and -3.48 or -4.52
        end
    end

    -- 4. Facility Deck 1 Outer Perimeter Clamping
    if ny > -1.0 and ny < 3.2 then
        nx = math.max(-18.5, math.min(18.5, nx))
        nz = math.max(-14.5, math.min(14.5, nz))
    end

    return nx, ny, nz
end"""

assert target1 in text, "target1 not found!"
text = text.replace(target1, rep1, 1)

# 2. graceTimer in resetAlienState
text = text.replace("graceTimer = 11.0", "graceTimer = 2.5", 1)
text = text.replace("graceTimer = 6.5", "graceTimer = 3.0", 1)

# 3. Vision Range
target3 = """    local visionRange = torchOn and (crouching and 11.5 or 16.5) or (crouching and 3.5 or 7.2)
    if lockdown then visionRange = visionRange + 3.0 end"""
rep3 = """    local visionRange = 22.0
    if torchOn then
        visionRange = crouching and 20.0 or 35.0
    else
        visionRange = crouching and 6.5 or 22.0
    end
    if lockdown then visionRange = visionRange + 4.0 end"""
assert target3 in text, "target3 not found!"
text = text.replace(target3, rep3, 1)

# 4. Chase mode dist3D check
target4 = """        if canSee and hasLineOfSight(wx, wy, wz, px, py, pz) then
            directChase = true"""
rep4 = """        if canSee and hasLineOfSight(wx, wy, wz, px, py, pz) and dist3D < 6.5 then
            directChase = true"""
assert target4 in text, "target4 not found!"
text = text.replace(target4, rep4, 1)

# 5. Search state
target5 = """    elseif searchTimer > 0.0 then
        -- Searching locally (sniffing, head panning, hunting posture)
        searchTimer = searchTimer - dt
        setAnim(self, "Idle_Loop", true, 0.72)
        if burnTimer <= 0.0 then self:set_light(0.25, 0.75, 0.40, 0.65, 3.8) end
        return"""

rep5 = """    elseif searchTimer > 0.0 then
        -- Searching locally: sniffing the air, panning head left and right, hunting stance!
        searchTimer = searchTimer - dt
        setAnim(self, "Idle_Loop", true, 0.72)
        local baseRotY = hela.get_global("xl_alien_base_yaw", 180.0)
        local panYaw = baseRotY + math.sin(hela.time() * 2.6) * 55.0
        self:set_rotation(0.0, panYaw, 0.0)
        if burnTimer <= 0.0 then self:set_light(0.85, 0.55, 0.15, 0.95, 4.2) end
        hissTimer = hissTimer - dt
        if hissTimer <= 0.0 then
            hissTimer = 2.2 + math.random() * 1.5
            hela.play_sound("assets/audio/xenolab/xeno_alien_hiss.wav", 0.65, wx, wy + 1.6, wz)
        end
        return"""
assert target5 in text, "target5 not found!"
text = text.replace(target5, rep5, 1)

# 6. Yaw capture on search start
target6 = """                    if isChasing and hasLastKnown then
                        hasLastKnown = false
                        searchTimer = 3.5
                    elseif investigatingNoise then
                        searchTimer = 3.2
                    end"""
rep6 = """                    if isChasing and hasLastKnown then
                        hasLastKnown = false
                        searchTimer = 3.8
                        local _, curYaw, _ = self:get_rotation()
                        hela.set_global("xl_alien_base_yaw", curYaw)
                    elseif investigatingNoise then
                        searchTimer = 3.2
                        local _, curYaw, _ = self:get_rotation()
                        hela.set_global("xl_alien_base_yaw", curYaw)
                    end"""
assert target6 in text, "target6 not found!"
text = text.replace(target6, rep6, 1)

# 7. resolveObstacles in movement
target7 = """        local ndx, ndy, ndz = dx / dist, dy / dist, dz / dist
        local step = math.min(dist, moveSpeed * dt)
        local nx = wx + ndx * step
        local ny = wy + ndy * step
        local nz = wz + ndz * step

        self:set_position(nx, ny, nz)"""
rep7 = """        local ndx, ndy, ndz = dx / dist, dy / dist, dz / dist
        local step = math.min(dist, moveSpeed * dt)
        local nx = wx + ndx * step
        local ny = wy + ndy * step
        local nz = wz + ndz * step

        -- Anti-clipping obstacle push-out (Reactor Core, Spine Bulkheads, Doors)
        nx, ny, nz = resolveObstacles(nx, ny, nz)

        self:set_position(nx, ny, nz)"""
assert target7 in text, "target7 not found!"
text = text.replace(target7, rep7, 1)

with open('tools/build_smart_alien_ai.py', 'w') as f:
    f.write(text)

print('Updated tools/build_smart_alien_ai.py successfully!')
