-- hud_demo.lua
-- Attach to any object in the scene to render a custom Lua-driven game HUD!
-- Coordinates (x, y, w, h) in [0, 1] are normalized fractions across the game viewport.

local score = 0

function OnStart(self)
    score = 0
    hela.log("[HUD Demo] Custom Lua HUD initialized on " .. self:get_name())
end

function OnUpdate(self, dt)
    score = score + dt * 10.0

    local vx, vy, vz = hela.player_velocity()
    local speed = math.sqrt(vx * vx + vz * vz)
    local grounded = hela.player_grounded()

    -- Top-center objective banner
    hela.ui_banner("MISSION: EXPLORE HELA WORLD", "Collect relics & test physics", 0.98, 0.78, 0.25)

    -- Bottom-left status card
    hela.ui_panel(0.02, 0.78, 0.24, 0.17, "PLAYER TELEMETRY", 0.05, 0.07, 0.10, 0.85)
    hela.ui_text(0.032, 0.825, string.format("SCORE: %05d", math.floor(score)), 1.0, 0.92, 0.35, 1.0)
    hela.ui_text(0.032, 0.855, string.format("SPEED: %.1f m/s (%s)", speed, grounded and "GROUND" or "AIR"), 0.75, 0.88, 1.0, 1.0)

    -- Momentum bar inside the card
    local speedRatio = math.min(1.0, speed / 9.5)
    hela.ui_bar(0.032, 0.895, 0.215, 0.024, speedRatio, "MOMENTUM", 0.25, 0.82, 0.55)
end
