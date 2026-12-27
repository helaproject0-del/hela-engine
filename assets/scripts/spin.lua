-- spin.lua : rotates the entity around Y. Replaces the hard-coded brazier spin in Scene::OnUpdate.
local speed = 120  -- degrees per second

function OnUpdate(self, dt)
    self:rotate(0, speed * dt, 0)
end
