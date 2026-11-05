-- bob.lua : gentle floating + slow spin (the old hard-coded "relic hover" behaviour).
local baseY, t = nil, 0

function OnStart(self)
    local _, y = self:get_position()
    baseY = y
end

function OnUpdate(self, dt)
    t = t + dt
    local x, _, z = self:get_position()
    self:set_position(x, baseY + math.sin(t * 2.0) * 0.12, z)
    self:rotate(20 * dt, 40 * dt, 0)
end
