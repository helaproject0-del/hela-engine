-- flicker.lua : torch/fire light flicker driven from script.
function OnUpdate(self, dt)
    local t = hela.time()
    local i = 3.0 + math.sin(t * 17.0) * 0.5 + math.sin(t * 5.3) * 0.4
    self:set_light(1.0, 0.55, 0.2, i)
end
