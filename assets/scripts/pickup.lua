-- pickup.lua : disappears and shows a message when the player walks close.
local radius = 1.6

function OnUpdate(self, dt)
    local px, py, pz = hela.player_position()
    if not px then return end
    local x, y, z = self:get_position()
    local dx, dy, dz = px - x, py - y, pz - z
    if dx*dx + dy*dy + dz*dz < radius * radius then
        hela.notify("Picked up: " .. self:get_name(), 3)
        self:destroy()
    end
end
