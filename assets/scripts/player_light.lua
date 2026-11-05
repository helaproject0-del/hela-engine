-- player_light.lua : example of using input. Hold F to light up an entity with a light component.
function OnUpdate(self, dt)
    if hela.key_down("F") then
        self:set_light(0.3, 0.8, 1.0, 6.0, 14.0)
    else
        self:set_light(0.3, 0.8, 1.0, 0.5, 8.0)
    end
end
