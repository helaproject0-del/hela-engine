-- jump_pad.lua
-- Attach to any platform/pad object. Launches the player upward when they step near it!

local launch_force = 14.0
local cooldown = 0.0

function OnUpdate(self, dt)
    if cooldown > 0.0 then
        cooldown = cooldown - dt
    end

    local px, py, pz = hela.player_position()
    local ex, ey, ez = self:get_position()
    local dx, dy, dz = px - ex, py - ey, pz - ez
    local dist = math.sqrt(dx * dx + dy * dy + dz * dz)

    if dist < 2.4 and cooldown <= 0.0 then
        hela.push_player(0.0, launch_force, 0.0)
        hela.notify("JUMP PAD ACTIVATED!", 2.0)
        cooldown = 0.85
    end
end
