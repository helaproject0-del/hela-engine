-- patrol.lua : moves the entity back and forth along X (moving platform / simple enemy path).
local startX, t = 0, 0
local range, speed = 4.0, 1.0

function OnStart(self)
    startX = select(1, self:get_position())
end

function OnUpdate(self, dt)
    t = t + dt * speed
    local _, y, z = self:get_position()
    self:set_position(startX + math.sin(t) * range, y, z)
end
