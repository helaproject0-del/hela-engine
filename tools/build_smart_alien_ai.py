import os

code = r'''-- ============================================================================
-- USCSS ACHERON // SPECIMEN X-09 (BIOMECHANICAL XENOMORPH PREDATOR AI v3.0)
--   * Full 37-Node 3D Graph Pathfinding (Deck 1 <-> Deck 2 <-> Sub-Level)
--   * Zero Wall-Clipping / Zero Door-Clipping / Full Corridor Clearance
--   * Alien: Isolation Style Acoustic & Visual Hunting with Last-Known Position
--   * True Line-of-Sight Tracking + Wide-Arch / Doorway Traversal
--   * Full 8-Weapon Combat Reactivity: Crits, Stagger, Flamethrower Burn, Vent Banish
--   * Dynamic Resident Evil Style Health Slashes -> Jumpscare Strike at 0 HP
-- ============================================================================

-- ----------------------------------------------------------------------------
-- 1. FACILITY 3D NAVIGATION GRAPH (37 PRECISE WAYPOINT NODES)
-- ----------------------------------------------------------------------------
local NAV_NODES = {
    -- Specimen Bio-Lab (Deck 1 West, Y = 0.0)
    [1]  = { x = -14.5, y =  0.0, z = -8.5, label = "LabNorthChamber" },
    [2]  = { x = -14.5, y =  0.0, z = -3.0, label = "LabCenter" },
    [3]  = { x = -14.5, y =  0.0, z =  2.0, label = "LabSouth" },
    [4]  = { x = -10.0, y =  0.0, z =  2.0, label = "DoorLabSouth" },
    [5]  = { x = -10.0, y =  0.0, z = -10.0, label = "DoorLabNorth" },

    -- Nostromo Ribbed Spine Corridor (X = -7.0, Y = 0.0)
    [6]  = { x = -7.0,  y =  0.0, z = -10.0, label = "SpineNorth" },
    [7]  = { x = -7.0,  y =  0.0, z = -5.0,  label = "SpineMidNorth" },
    [8]  = { x = -7.0,  y =  0.0, z =  0.0,  label = "SpineArch" },
    [9]  = { x = -7.0,  y =  0.0, z =  2.0,  label = "SpineMidSouth" },
    [10] = { x = -7.0,  y =  0.0, z =  7.0,  label = "SpineSouth" },
    [11] = { x = -7.0,  y =  0.0, z =  12.0, label = "SpineCryo" },

    -- Cryo Stasis Bay (Deck 1 South-West, Y = 0.0)
    [12] = { x = -10.0, y =  0.0, z =  12.0, label = "DoorCryoSpine" },
    [13] = { x = -15.5, y =  0.0, z =  12.0, label = "CryoCenter" },

    -- Central Atrium West & Open Archway (X: [-4, 0], Y = 0.0)
    [14] = { x = -4.0,  y =  0.0, z =  0.0,  label = "AtriumArch" },
    [15] = { x = -1.5,  y =  0.0, z =  0.0,  label = "AtriumWestCenter" },
    [16] = { x = -1.5,  y =  0.0, z = -4.0,  label = "AtriumWestNorth" },
    [17] = { x = -1.5,  y =  0.0, z =  4.0,  label = "AtriumWestSouth" },

    -- Central Atrium Core Ring (Clear of Reactor Core at X=2, Z=0)
    [18] = { x =  2.0,  y =  0.0, z = -4.2,  label = "AtriumNorthWalkway" },
    [19] = { x =  2.0,  y =  0.0, z =  4.2,  label = "AtriumSouthWalkway" },
    [20] = { x =  5.5,  y =  0.0, z = -3.5,  label = "AtriumEastNorth" },
    [21] = { x =  5.5,  y =  0.0, z =  0.0,  label = "AtriumEastCenter" },
    [22] = { x =  5.5,  y =  0.0, z =  3.5,  label = "AtriumEastSouth" },

    -- Medical Surgery Bay (Deck 1 East-North, Y = 0.0)
    [23] = { x =  8.0,  y =  0.0, z = -4.0,  label = "DoorMedical" },
    [24] = { x = 13.5,  y =  0.0, z = -4.5,  label = "MedBayCenter" },
    [25] = { x = 14.0,  y =  0.0, z =  0.0,  label = "DoorMedSecurity" },

    -- Security Control Room (Deck 1 East-South, Y = 0.0)
    [26] = { x =  8.0,  y =  0.0, z =  4.0,  label = "DoorSecurity" },
    [27] = { x = 13.5,  y =  0.0, z =  4.5,  label = "SecurityCenter" },

    -- Deck 2 Stairs UP (North Atrium, Z = -6.8, Y: 0.0 -> 4.0)
    [28] = { x = -2.2,  y =  0.0, z = -6.8,  label = "NorthStairsFoot" },
    [29] = { x =  2.0,  y =  2.0, z = -6.8,  label = "NorthStairsMid" },
    [30] = { x =  6.5,  y =  4.0, z = -6.8,  label = "Deck2TopLanding" },
    [31] = { x =  6.6,  y =  4.0, z =  0.0,  label = "Deck2CatwalkEast" },
    [32] = { x = 13.5,  y =  4.0, z =  0.0,  label = "Deck2Mainframe" },

    -- Sub-Level Stairs DOWN (South Atrium, Z = +6.8, Y: 0.0 -> -3.8)
    [33] = { x =  5.8,  y =  0.0, z =  6.8,  label = "SouthStairsHead" },
    [34] = { x =  1.8,  y = -1.9, z =  6.8,  label = "SouthStairsMid" },
    [35] = { x = -2.5,  y = -3.8, z =  6.8,  label = "SubLevelLanding" },
    [36] = { x = -11.5, y = -3.8, z =  6.8,  label = "SubTunnelWest" },
    [37] = { x =  4.5,  y = -3.8, z =  6.8,  label = "SubAirlockApproach" },
}

-- Bidirectional unobstructed graph connections
local NAV_EDGES = {
    [1]  = { 2, 5 },
    [2]  = { 1, 3 },
    [3]  = { 2, 4 },
    [4]  = { 3, 9 },
    [5]  = { 1, 6 },

    [6]  = { 5, 7 },
    [7]  = { 6, 8 },
    [8]  = { 7, 9, 14 },
    [9]  = { 4, 8, 10 },
    [10] = { 9, 11 },
    [11] = { 10, 12 },

    [12] = { 11, 13 },
    [13] = { 12 },

    [14] = { 8, 15 },
    [15] = { 14, 16, 17 },
    [16] = { 15, 18, 28 },
    [17] = { 15, 19 },

    [18] = { 16, 20, 23 },
    [19] = { 17, 22, 26, 33 },
    [20] = { 18, 21 },
    [21] = { 20, 22 },
    [22] = { 19, 21 },

    [23] = { 18, 24 },
    [24] = { 23, 25 },
    [25] = { 24, 27 },

    [26] = { 19, 27 },
    [27] = { 25, 26 },

    [28] = { 16, 29 },
    [29] = { 28, 30 },
    [30] = { 29, 31 },
    [31] = { 30, 32 },
    [32] = { 31 },

    [33] = { 19, 34 },
    [34] = { 33, 35 },
    [35] = { 34, 36, 37 },
    [36] = { 35 },
    [37] = { 35 },
}

-- ----------------------------------------------------------------------------
-- 2. ATMOSPHERIC 3-FLOOR PATROL SEQUENCE
-- ----------------------------------------------------------------------------
local PATROL_SEQUENCE = {
    -- 1. Specimen Lab North -> South
    2, 3, 4,
    -- 2. Exit to Spine Corridor
    9, 10, 11,
    -- 3. Spine Corridor Northward
    10, 9, 8, 7, 6,
    -- 4. Cross into Central Atrium via Wide Archway
    7, 8, 14, 15,
    -- 5. Atrium North Walkway -> Med Bay -> Security
    16, 18, 23, 24, 25, 27, 26, 19,
    -- 6. Ascend North Stairs to Deck 2 Server Aisle
    16, 28, 29, 30, 31, 32,
    -- 7. Descend to Deck 1 & enter Sub-Level Flooded Tunnel
    31, 30, 29, 28, 16, 15, 17, 19, 33, 34, 35, 36, 37,
    -- 8. Return to Deck 1 & loop back to Specimen Lab
    35, 34, 33, 19, 17, 15, 14, 8, 9, 4, 3, 2, 1
}

-- ----------------------------------------------------------------------------
-- 3. AI RUNTIME STATE
-- ----------------------------------------------------------------------------
local patrolIdx = 1
local activePath = {}
local activePathIdx = 1
local repathTimer = 0.0
local searchTimer = 0.0
local pauseTimer = 0.0
local stepTimer = 0.0
local hissTimer = 6.5
local jumpscareTimer = 0.0
local graceTimer = 2.5
local alertTimer = 0.0
local currentAnim = ""
local lastResetGen = -1
local socketsBound = false

-- Last Known Player Position for dynamic pursuit after line-of-sight break
local lastKnownX = 0.0
local lastKnownY = 0.0
local lastKnownZ = 0.0
local hasLastKnown = false

-- Combat Reactivity State
local maxAlienHp = 480.0
local alienHp = 480.0
local staggerAccum = 0.0
local staggerTimer = 0.0
local fleeTimer = 0.0
local burnTimer = 0.0
local burnTickTimer = 0.0
local ventRetreatTimer = 0.0
local attackCooldown = 0.0
local combatUiTimer = 0.0

-- ----------------------------------------------------------------------------
-- 4. PATHFINDING & NAVIGATION UTILITIES
-- ----------------------------------------------------------------------------
local function findNearestNode(x, y, z)
    local best = 1
    local bestScore = 1e9
    for i, n in ipairs(NAV_NODES) do
        local dx = n.x - x
        local dy = (n.y - y) * 3.5 -- heavily penalize different floors
        local dz = n.z - z
        local d = dx * dx + dy * dy + dz * dz
        if d < bestScore then
            bestScore = d
            best = i
        end
    end
    return best
end

local function dijkstraPath(startNode, goalNode)
    if startNode == goalNode then return { goalNode } end
    local dist = {}
    local parent = {}
    local visited = {}
    for i = 1, #NAV_NODES do
        dist[i] = 1e9
        visited[i] = false
    end
    dist[startNode] = 0.0

    for _ = 1, #NAV_NODES do
        local u = -1
        local bestD = 1e9
        for i = 1, #NAV_NODES do
            if (not visited[i]) and dist[i] < bestD then
                bestD = dist[i]
                u = i
            end
        end
        if u == -1 or u == goalNode then break end
        visited[u] = true

        local neighbors = NAV_EDGES[u]
        if neighbors then
            local pu = NAV_NODES[u]
            for _, v in ipairs(neighbors) do
                if not visited[v] then
                    local pv = NAV_NODES[v]
                    local dx = pu.x - pv.x
                    local dy = (pu.y - pv.y) * 2.0
                    local dz = pu.z - pv.z
                    local w = math.sqrt(dx * dx + dy * dy + dz * dz)
                    local alt = dist[u] + w
                    if alt < dist[v] then
                        dist[v] = alt
                        parent[v] = u
                    end
                end
            end
        end
    end

    if dist[goalNode] >= 1e8 then return { goalNode } end
    local path = {}
    local curr = goalNode
    while curr and curr ~= startNode do
        table.insert(path, curr)
        curr = parent[curr]
    end
    table.insert(path, startNode)

    -- Reverse path so start is first
    local n = #path
    for i = 1, math.floor(n / 2) do
        local tmp = path[i]
        path[i] = path[n - i + 1]
        path[n - i + 1] = tmp
    end
    return path
end

local function setAnim(self, clipName, loop, speed, force)
    if currentAnim ~= clipName or force then
        currentAnim = clipName
        self:play_animation(clipName, loop, speed, force == true)
    end
end

local function setXenoPartsVisible(vis)
    for _, nm in ipairs({ "Xeno_Head", "Xeno_Carapace", "Xeno_Tail", "Xeno_Claws_L", "Xeno_Claws_R" }) do
        local e = hela.find(nm)
        if e and e:is_valid() then e:set_active(vis) end
    end
end

local function bindXenomorphSockets(self)
    local head = hela.find("Xeno_Head")
    if head and head:is_valid() then
        self:attach_socket("head", head, 0.0, 0.09, 0.04, -6.0, 0.0, 0.0, 1.08, 1.08, 1.08)
    end
    local carapace = hela.find("Xeno_Carapace")
    if carapace and carapace:is_valid() then
        self:attach_socket("spine_02", carapace, 0.0, 0.06, -0.02, 4.0, 0.0, 0.0, 1.10, 1.10, 1.10)
    end
    local tail = hela.find("Xeno_Tail")
    if tail and tail:is_valid() then
        self:attach_socket("pelvis", tail, 0.0, -0.04, -0.06, -34.0, 0.0, 0.0, 1.05, 1.05, 1.05)
    end
    local clawL = hela.find("Xeno_Claws_L")
    if clawL and clawL:is_valid() then
        self:attach_socket("hand_l", clawL, 0.0, 0.0, 0.04, 0.0, 0.0, 0.0, 1.12, 1.12, 1.12)
    end
    local clawR = hela.find("Xeno_Claws_R")
    if clawR and clawR:is_valid() then
        self:attach_socket("hand_r", clawR, 0.0, 0.0, 0.04, 0.0, 0.0, 0.0, 1.12, 1.12, 1.12)
    end
    socketsBound = true
end

local function alienLookAt(self, tx, ty, tz)
    local wx, wy, wz = self:get_position()
    local dx = tx - wx
    local dz = tz - wz
    local len = math.sqrt(dx * dx + dz * dz)
    if len > 0.0001 then
        local yaw = math.atan(dx, dz) * (180.0 / 3.1415926535) + 180.0
        self:set_rotation(0.0, yaw, 0.0)
    end
end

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
end

local function getDifficultyParams()
    local diff = math.floor(hela.get_global("xl_difficulty", 2))
    if diff <= 1 then     -- STORY
        return 340.0, 28.0, 0.85, 38.0
    elseif diff >= 3 then -- NIGHTMARE
        return 660.0, 58.0, 1.18, 16.0
    else                  -- SURVIVOR (default)
        return 480.0, 42.0, 1.00, 26.0
    end
end

local function hasLineOfSight(wx, wy, wz, px, py, pz)
    if math.abs(wy - py) > 2.4 then return false end
    local dx = px - wx
    local dy = (py + 1.35) - (wy + 1.55)
    local dz = pz - wz
    local dist = math.sqrt(dx * dx + dy * dy + dz * dz)
    if dist < 0.85 then return true end
    local hitEnt, _, _, _, hdist = hela.raycast(wx, wy + 1.55, wz, dx / dist, dy / dist, dz / dist, dist - 0.55)
    if hdist and hdist < (dist - 0.60) then
        if not hitEnt or not hitEnt:is_valid() then return false end
        local nm = hitEnt:get_name()
        if nm ~= "Specimen_X09" and not string.find(nm, "Xeno_", 1, true) then
            return false
        end
    end
    return true
end

local function resetAlienState(self)
    local mHp = getDifficultyParams()
    maxAlienHp = mHp
    alienHp = mHp
    patrolIdx = 1
    activePath = { 2 }
    activePathIdx = 1
    repathTimer = 0.0
    searchTimer = 0.0
    pauseTimer = 0.0
    graceTimer = 11.0
    jumpscareTimer = 0.0
    hasLastKnown = false
    staggerAccum = 0.0
    staggerTimer = 0.0
    fleeTimer = 0.0
    burnTimer = 0.0
    ventRetreatTimer = 0.0
    attackCooldown = 0.0
    combatUiTimer = 0.0
    setXenoPartsVisible(true)
    self:set_position(-14.5, 0.0, -8.5)
    self:set_rotation(0.0, 180.0, 0.0)
    hela.set_global("xl_alien_hp_frac", 1.0)
    hela.set_global("xl_alien_combat_ui", 0.0)
    hela.set_global("xl_alien_dmg_pending", 0.0)
    hela.set_global("xl_alien_stagger_pending", 0.0)
    hela.set_global("xl_alien_burn_timer", 0.0)
    hela.set_global("xl_alien_in_vents", 0)
    setAnim(self, "Idle_Loop", true, 0.82, true)
end

function OnStart(self)
    bindXenomorphSockets(self)
    resetAlienState(self)
    hela.set_global("xl_threat", 0.0)
    hela.set_global("xl_spotted", 0)
    local sx, sy, sz = self:get_position()
    hela.set_global("xl_alien_x", sx)
    hela.set_global("xl_alien_y", sy)
    hela.set_global("xl_alien_z", sz)
end

function OnUpdate(self, dt)
    if not socketsBound then bindXenomorphSockets(self) end

    local rGen = math.floor(hela.get_global("xl_reset_gen", 0))
    if rGen ~= lastResetGen then
        lastResetGen = rGen
        resetAlienState(self)
    end

    local phase = math.floor(hela.get_global("xl_phase", 0))

    -- Idle menacingly during Title / Intro / Ending / Game Over
    if phase == 0 or phase == 1 or phase == 4 or phase == 5 then
        self:set_light(0.18, 0.65, 0.55, 0.55, 3.6)
        setAnim(self, "Idle_Loop", true, 0.72)
        return
    end

    -- Freeze AI while Paused, PDA Inventory, or Terminal Log is open
    if hela.get_global("xl_paused", 0) > 0.5 or hela.get_global("xl_inv_open", 0) > 0.5 or hela.get_global("xl_log_open", 0) > 0.5 then
        setAnim(self, "Idle_Loop", true, 0.35)
        return
    end

    -- Vent Retreat Cooldown after player banishes Specimen X-09 with heavy firepower!
    if ventRetreatTimer > 0.0 then
        ventRetreatTimer = ventRetreatTimer - dt
        hela.set_global("xl_threat", 0.0)
        hela.set_global("xl_spotted", 0)
        hela.set_global("xl_alien_in_vents", 1)
        hela.set_global("xl_alien_combat_ui", 0.0)
        hela.set_global("xl_alien_x", 999.0)
        hela.set_global("xl_alien_y", 999.0)
        hela.set_global("xl_alien_z", 999.0)
        if ventRetreatTimer <= 0.0 then
            -- Re-emerge from a distant ceiling vent with a terrifying roar!
            local mHp = getDifficultyParams()
            maxAlienHp = mHp
            alienHp = mHp
            staggerAccum = 0.0
            burnTimer = 0.0
            hela.set_global("xl_alien_in_vents", 0)
            hela.set_global("xl_alien_hp_frac", 1.0)
            setXenoPartsVisible(true)
            local px, py, pz = hela.player_position()
            -- Pick a Deck 1 node farthest from player so it does not spawn on top of player
            local candidateNodes = { 1, 6, 11, 18, 24, 27 }
            local bestNode = 1
            local bestD2 = -1.0
            for _, nIdx in ipairs(candidateNodes) do
                local n = NAV_NODES[nIdx]
                local d2 = (n.x - px)^2 + (n.z - pz)^2
                if d2 > bestD2 then bestD2 = d2; bestNode = nIdx end
            end
            local sw = NAV_NODES[bestNode]
            self:set_position(sw.x, sw.y, sw.z)
            self:set_rotation(0.0, 180.0, 0.0)
            patrolIdx = 1
            activePath = { bestNode }
            activePathIdx = 1
            hela.play_sound("assets/audio/xenolab/xeno_vent_thud.wav", 0.85, sw.x, sw.y + 2.5, sw.z)
            hela.play_sound("assets/audio/xenolab/xeno_alien_hiss.wav", 0.72, sw.x, sw.y + 1.8, sw.z)
            hela.notify("WARNING: SPECIMEN X-09 HAS RE-ENTERED THE DECK FROM THE VENTS!", 3.6)
        end
        return
    end

    local wx, wy, wz = self:get_position()
    hela.set_global("xl_alien_x", wx)
    hela.set_global("xl_alien_y", wy)
    hela.set_global("xl_alien_z", wz)

    local px, py, pz = hela.player_position()

    -- ===================== ACTIVE XENOMORPH JUMPSCARE STRIKE (PHASE 3) =====================
    if jumpscareTimer > 0.0 then
        jumpscareTimer = jumpscareTimer - dt
        local cx, cy, cz = hela.camera_position()
        local fx, fy, fz = hela.camera_forward()
        local distJ = 0.84 + math.sin(hela.time() * 38.0) * 0.05
        local jx = px + fx * distJ
        local jz = pz + fz * distJ
        local jy = py - 0.15
        self:set_position(jx, jy, jz)
        alienLookAt(self, px, py, pz)

        local strobe = (math.sin(hela.time() * 48.0) > -0.15) and 16.0 or 3.0
        local bioFlash = (math.cos(hela.time() * 26.0) > 0.0)
        if bioFlash then
            self:set_light(1.0, 0.08, 0.06, strobe, 9.0)
        else
            self:set_light(0.25, 1.0, 0.55, strobe * 0.75, 8.5)
        end
        setAnim(self, "Sword_Attack", true, 1.65)

        local dx = jx - cx
        local dy = (jy + 1.82) - cy
        local dz = jz - cz
        local hDist = math.sqrt(dx * dx + dz * dz)
        local yaw = math.atan(dz, dx) * (180.0 / 3.14159265)
        local pitch = math.atan(dy, math.max(hDist, 0.01)) * (180.0 / 3.14159265)
        hela.set_cutscene_camera(true, cx, cy, cz, yaw + math.sin(hela.time() * 55.0) * 3.8, pitch + math.cos(hela.time() * 46.0) * 2.6, 40.0)
        hela.camera_shake(0.88)
        hela.set_global("xl_threat", 1.0)

        if jumpscareTimer <= 0.0 then
            hela.set_cutscene_camera(false)
            local attempt = math.floor(hela.get_global("xl_attempt", 1)) + 1
            if attempt > 3 then
                hela.set_global("xl_gameover", 1)
                hela.set_global("xl_phase", 5)
                self:set_position(-14.5, 0.0, -8.5)
                self:set_rotation(0.0, 180.0, 0.0)
                setAnim(self, "Idle_Loop", true, 0.75)
            else
                hela.set_global("xl_attempt", attempt)
                hela.set_global("xl_hp", 100.0)
                hela.set_global("xl_phase", 2)
                hela.set_global("xl_banner_id", attempt)
                hela.set_global("xl_banner_timer", 4.6)
                hela.set_global("xl_hiding", 0)
                hela.set_global("xl_spotted", 0)
                hela.set_global("xl_threat", 0.0)
                hela.set_crouch(false)
                hela.set_input_frozen(false)
                hela.set_hud_visibility(false, true)
                hela.set_player_position(-14.6, 0.25, 11.8)
                hela.set_camera_rotation(0.0, -4.0)
                self:set_position(2.0, 0.0, -4.2)
                self:set_rotation(0.0, 180.0, 0.0)
                patrolIdx = 1
                activePath = { 18 }
                activePathIdx = 1
                graceTimer = 3.0
                hela.play_sound("assets/audio/xenolab/xeno_ambience_hull.wav", 0.55)
            end
        end
        return
    end

    -- ===================== PROCESS PLAYER WEAPON DAMAGE, STAGGER & FLAMETHROWER BURN =====================
    local mHp, clawDmg, speedMult, retreatDur = getDifficultyParams()
    maxAlienHp = mHp
    if alienHp > maxAlienHp then alienHp = maxAlienHp end

    local pendDmg = hela.get_global("xl_alien_dmg_pending", 0.0)
    local pendStag = hela.get_global("xl_alien_stagger_pending", 0.0)
    local extBurn = hela.get_global("xl_alien_burn_timer", 0.0)
    if extBurn > burnTimer then burnTimer = extBurn end
    hela.set_global("xl_alien_burn_timer", 0.0)

    if pendDmg > 0.0 then
        hela.set_global("xl_alien_dmg_pending", 0.0)
        hela.set_global("xl_alien_stagger_pending", 0.0)
        alienHp = alienHp - pendDmg
        staggerAccum = staggerAccum + pendStag
        combatUiTimer = 6.0
        alertTimer = 6.5
        hela.set_global("xl_spotted", 1)

        if staggerAccum >= 58.0 then
            staggerAccum = 0.0
            staggerTimer = 1.25
            hela.play_sound("assets/audio/xenolab/xeno_pain_screech.wav", 0.85, wx, wy + 1.8, wz)
            hela.spawn_sparks(wx, wy + 1.4, wz, 0.52, 1.0, 0.22, 26)
        end
    end

    if burnTimer > 0.0 then
        burnTimer = math.max(0.0, burnTimer - dt)
        burnTickTimer = burnTickTimer - dt
        fleeTimer = math.max(fleeTimer, 2.8) -- Alien: Isolation style fire repulsion!
        combatUiTimer = 6.0
        if burnTickTimer <= 0.0 then
            burnTickTimer = 0.28
            alienHp = alienHp - 14.0
            hela.spawn_sparks(wx, wy + 1.3, wz, 1.0, 0.48, 0.08, 12)
        end
        self:set_light(1.0, 0.45, 0.08, 7.5, 9.0)
    end

    if combatUiTimer > 0.0 then combatUiTimer = math.max(0.0, combatUiTimer - dt) end
    hela.set_global("xl_alien_hp_frac", math.max(0.0, alienHp / math.max(1.0, maxAlienHp)))
    hela.set_global("xl_alien_combat_ui", combatUiTimer > 0.0 and 1.0 or 0.0)

    -- Banished / Downed into the Vents!
    if alienHp <= 0.0 then
        ventRetreatTimer = retreatDur
        setXenoPartsVisible(false)
        self:set_position(wx, wy - 40.0, wz)
        self:set_light(0.0, 0.0, 0.0, 0.0, 1.0)
        hela.spawn_explosion(wx, wy + 1.2, wz, 35)
        hela.spawn_shockwave(wx, wy + 1.0, wz, 0.45, 1.0, 0.28)
        hela.play_sound("assets/audio/xenolab/xeno_pain_screech.wav", 0.96)
        hela.play_sound("assets/audio/xenolab/xeno_vent_thud.wav", 0.85)
        hela.set_global("xl_hitmarker_t", 0.35)
        hela.set_global("xl_hitmarker_type", 4)
        local kills = math.floor(hela.get_global("xl_kills", 0)) + 1
        hela.set_global("xl_kills", kills)
        hela.notify(string.format("SPECIMEN X-09 REPELLED INTO VENTS! (%ds WINDOW)", math.floor(retreatDur)), 4.0)
        return
    end

    if staggerTimer > 0.0 then
        staggerTimer = staggerTimer - dt
        self:set_light(0.55, 1.0, 0.24, 3.8, 7.0)
        setAnim(self, "Idle_Loop", true, 0.45)
        return
    end

    if graceTimer > 0.0 then graceTimer = graceTimer - dt end
    if attackCooldown > 0.0 then attackCooldown = attackCooldown - dt end

    -- ===================== SENSORY PERCEPTION (HEARING & SIGHT) =====================
    local hiding = hela.get_global("xl_hiding", 0) > 0.5
    local torchOn = hela.get_global("xl_torch_on", 1) > 0.5
    local crouching = hela.get_global("xl_crouching", 0) > 0.5
    local lockdown = hela.get_global("xl_lockdown", 0) > 0.5
    local attempt = math.floor(hela.get_global("xl_attempt", 1))

    local dxP = px - wx
    local dyP = py - wy
    local dzP = pz - wz
    local dist3D = math.sqrt(dxP * dxP + dyP * dyP + dzP * dzP)
    local sameFloor = (math.abs(dyP) < 2.2)

    local threat = math.max(0.0, math.min(1.0, 1.0 - (dist3D - 2.0) / 14.5))
    hela.set_global("xl_threat", threat)

    local visionRange = 22.0
    if torchOn then
        visionRange = crouching and 20.0 or 35.0
    else
        visionRange = crouching and 6.5 or 22.0
    end
    if lockdown then visionRange = visionRange + 4.0 end
    local canSee = (not hiding) and sameFloor and (graceTimer <= 0.0) and (dist3D < visionRange) and hasLineOfSight(wx, wy, wz, px, py, pz)

    local noiseTimer = hela.get_global("xl_noise_timer", 0.0)
    local investigatingNoise = (noiseTimer > 0.0) and (graceTimer <= 0.0)

    local prevSpotted = hela.get_global("xl_spotted", 0) > 0.5
    if canSee then
        alertTimer = 5.5
        hela.set_global("xl_spotted", 1)
        lastKnownX, lastKnownY, lastKnownZ = px, py, pz
        hasLastKnown = true
        searchTimer = 0.0
        if not prevSpotted then
            hela.play_sound("assets/audio/xenolab/xeno_alien_screech.wav", 0.88, wx, wy + 1.8, wz)
            hela.camera_shake(0.24)
        end
    elseif alertTimer > 0.0 and not hiding then
        alertTimer = alertTimer - dt
        hela.set_global("xl_spotted", 1)
    else
        alertTimer = 0.0
        hela.set_global("xl_spotted", 0)
    end

    local isFleeing = (fleeTimer > 0.0)
    if isFleeing then fleeTimer = math.max(0.0, fleeTimer - dt) end
    local isChasing = (not isFleeing) and (hela.get_global("xl_spotted", 0) > 0.5) and (not hiding) and sameFloor

    -- Melee Claw Strike vs Fatal Jumpscare Strike!
    if (not hiding) and (not isFleeing) and sameFloor and (graceTimer <= 0.0) and (dist3D < 1.68) and (attackCooldown <= 0.0) then
        alienLookAt(self, px, py, pz)
        local hp = hela.get_global("xl_hp", 100.0)
        hp = hp - clawDmg
        hela.set_global("xl_hp", math.max(0.0, hp))
        attackCooldown = 1.35

        -- Directional damage arc angle relative to camera forward/right
        local cfx, _, cfz = hela.camera_forward()
        local crx, _, crz = hela.camera_right()
        local toAx, toAz = wx - px, wz - pz
        local relF = toAx * cfx + toAz * cfz
        local relR = toAx * crx + toAz * crz
        hela.set_global("xl_dmg_angle", math.atan(relR, relF))
        hela.set_global("xl_dmg_flash", 0.85)

        if hp <= 0.0 then
            jumpscareTimer = 1.95
            hela.set_global("xl_phase", 3)
            hela.set_global("xl_spotted", 1)
            hela.set_input_frozen(true)
            hela.set_hud_visibility(false, false)
            hela.play_sound("assets/audio/xenolab/xeno_alien_screech.wav", 0.96)
            hela.play_sound("assets/audio/xenolab/xeno_blast_door_slam.wav", 0.72)
            return
        else
            hela.play_sound("assets/audio/xenolab/xeno_alien_hiss.wav", 0.90, wx, wy + 1.6, wz)
            hela.play_sound("assets/audio/freesound/combat_sword_slash.wav", 0.72)
            hela.camera_shake(0.55)
            -- Push player slightly back so they can counter with weapons
            local len = math.max(0.1, math.sqrt(dxP * dxP + dzP * dzP))
            hela.push_player((dxP / len) * 4.5, 1.2, (dzP / len) * 4.5)
            setAnim(self, "Sword_Attack", false, 1.55, true)
            return
        end
    end

    -- ===================== AI REPATHING & GOAL DETERMINATION =====================
    repathTimer = repathTimer - dt
    local moveSpeed = (2.15 + (attempt - 1) * 0.30 + (lockdown and 0.40 or 0.0)) * speedMult
    local animName = "Walk_Loop"
    local animRate = 1.05

    local targetX, targetY, targetZ = wx, wy, wz
    local directChase = false

    if isFleeing then
        -- Flee away from player to the farthest Deck 1 node
        if repathTimer <= 0.0 or #activePath == 0 then
            repathTimer = 1.2
            local startN = findNearestNode(wx, wy, wz)
            local candidateNodes = { 1, 6, 11, 24, 27 }
            local bestGoal = 1
            local bestD2 = -1.0
            for _, g in ipairs(candidateNodes) do
                local gn = NAV_NODES[g]
                local d2 = (gn.x - px)^2 + (gn.z - pz)^2
                if d2 > bestD2 then bestD2 = d2; bestGoal = g end
            end
            activePath = dijkstraPath(startN, bestGoal)
            activePathIdx = 1
        end
        moveSpeed = 4.3
        animName = "Sprint_Loop"
        animRate = 1.35
        self:set_light(1.0, 0.42, 0.08, 6.5, 8.0)

    elseif isChasing then
        -- Chase Mode: Direct pursuit if clear line-of-sight, otherwise Dijkstra path to last seen!
        if canSee and hasLineOfSight(wx, wy, wz, px, py, pz) and dist3D < 6.5 then
            directChase = true
            targetX, targetY, targetZ = px, py, pz
            activePath = {}
            activePathIdx = 1
        else
            if repathTimer <= 0.0 or #activePath == 0 or activePathIdx > #activePath then
                repathTimer = 0.55
                local startN = findNearestNode(wx, wy, wz)
                local goalTargetX = hasLastKnown and lastKnownX or px
                local goalTargetY = hasLastKnown and lastKnownY or py
                local goalTargetZ = hasLastKnown and lastKnownZ or pz
                local goalN = findNearestNode(goalTargetX, goalTargetY, goalTargetZ)
                activePath = dijkstraPath(startN, goalN)
                activePathIdx = 1
            end
        end
        moveSpeed = (3.85 + (attempt - 1) * 0.38 + (lockdown and 0.35 or 0.0)) * speedMult
        animName = "Sprint_Loop"
        animRate = 1.40
        if burnTimer <= 0.0 then self:set_light(0.90, 0.12, 0.08, 1.45, 5.5) end

    elseif investigatingNoise then
        -- Acoustic Hunting: Pathfind to sound origin
        local nx = hela.get_global("xl_noise_x", wx)
        local ny = hela.get_global("xl_noise_y", wy)
        local nz = hela.get_global("xl_noise_z", wz)
        if repathTimer <= 0.0 or #activePath == 0 or activePathIdx > #activePath then
            repathTimer = 0.85
            local startN = findNearestNode(wx, wy, wz)
            local goalN = findNearestNode(nx, ny, nz)
            activePath = dijkstraPath(startN, goalN)
            activePathIdx = 1
        end
        moveSpeed = (3.10 + (attempt - 1) * 0.25) * speedMult
        animName = "Jog_Fwd_Loop"
        animRate = 1.20
        if burnTimer <= 0.0 then self:set_light(0.48, 0.72, 0.22, 0.85, 4.5) end

    elseif searchTimer > 0.0 then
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
        return

    else
        -- Standard Atmospheric Facility Patrol Loop
        if pauseTimer > 0.0 then
            pauseTimer = pauseTimer - dt
            setAnim(self, "Idle_Loop", true, 0.76)
            return
        end

        if #activePath == 0 or activePathIdx > #activePath then
            local currGoal = PATROL_SEQUENCE[patrolIdx]
            patrolIdx = patrolIdx + 1
            if patrolIdx > #PATROL_SEQUENCE then patrolIdx = 1 end
            local nextGoal = PATROL_SEQUENCE[patrolIdx]
            local startN = findNearestNode(wx, wy, wz)
            activePath = dijkstraPath(startN, nextGoal)
            activePathIdx = 1

            if math.random() < 0.28 then
                pauseTimer = 1.2 + math.random() * 1.5
            end
        end

        moveSpeed = (2.15 + (attempt - 1) * 0.25) * speedMult
        animName = "Walk_Loop"
        animRate = 1.05
        if burnTimer <= 0.0 then self:set_light(0.18, 0.62, 0.52, 0.58, 3.8) end
    end

    -- ===================== ADVANCE ALONG ACTIVE PATH =====================
    if not directChase then
        if activePathIdx <= #activePath then
            local nIdx = activePath[activePathIdx]
            local node = NAV_NODES[nIdx]
            targetX, targetY, targetZ = node.x, node.y, node.z

            local dX = targetX - wx
            local dY = targetY - wy
            local dZ = targetZ - wz
            local hDistSq = dX * dX + dZ * dZ
            if hDistSq < (0.65 * 0.65) and math.abs(dY) < 1.2 then
                activePathIdx = activePathIdx + 1
                if activePathIdx > #activePath then
                    if isChasing and hasLastKnown then
                        hasLastKnown = false
                        searchTimer = 3.8
                        local _, curYaw, _ = self:get_rotation()
                        hela.set_global("xl_alien_base_yaw", curYaw)
                    elseif investigatingNoise then
                        searchTimer = 3.2
                        local _, curYaw, _ = self:get_rotation()
                        hela.set_global("xl_alien_base_yaw", curYaw)
                    end
                end
            end
        else
            setAnim(self, "Idle_Loop", true, 0.75)
            return
        end
    end

    -- Smooth forward motion along current segment
    local dx = targetX - wx
    local dy = targetY - wy
    local dz = targetZ - wz
    local dist = math.sqrt(dx * dx + dy * dy + dz * dz)

    if dist > 0.12 then
        local ndx, ndy, ndz = dx / dist, dy / dist, dz / dist
        local step = math.min(dist, moveSpeed * dt)
        local nx = wx + ndx * step
        local ny = wy + ndy * step
        local nz = wz + ndz * step

        -- Anti-clipping obstacle push-out (Reactor Core, Spine Bulkheads, Doors)
        nx, ny, nz = resolveObstacles(nx, ny, nz)

        self:set_position(nx, ny, nz)
        alienLookAt(self, nx + ndx * 2.0, ny, nz + ndz * 2.0)
        setAnim(self, animName, true, animRate)

        -- Anticipate and signal opening of any Blast Doors along the path
        hela.set_global("xl_door_req_t", hela.time())
        hela.set_global("xl_door_req_x", nx)
        hela.set_global("xl_door_req_y", ny)
        hela.set_global("xl_door_req_z", nz)

        stepTimer = stepTimer - dt
        if stepTimer <= 0.0 then
            stepTimer = isChasing and 0.28 or (investigatingNoise and 0.38 or 0.56)
            local vol = math.max(0.18, math.min(0.85, 0.22 + threat * 0.60))
            hela.play_sound("assets/audio/xenolab/xeno_vent_thud.wav", vol * 0.62, nx, ny + 0.3, nz)
        end
    else
        setAnim(self, "Idle_Loop", true, 0.78)
    end

    -- Ambient Predatory Hissing
    hissTimer = hissTimer - dt
    if hissTimer <= 0.0 then
        hissTimer = isChasing and (3.0 + math.random() * 2.0) or (7.5 + math.random() * 6.0)
        local vol = isChasing and 0.75 or (0.32 + threat * 0.42)
        hela.play_sound("assets/audio/xenolab/xeno_alien_hiss.wav", vol, wx, wy + 1.8, wz)
    end
end
'''

with open("assets/scripts/xenolab/alien_ai.lua", "w", encoding="ascii") as f:
    f.write(code)

print(f"Successfully generated clean AI in assets/scripts/xenolab/alien_ai.lua ({len(code)} bytes)")
