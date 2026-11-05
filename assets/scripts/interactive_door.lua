-- interactive_door.lua
-- Attach to any door / gate / lever entity. Press [E] near it to open or close!

local isOpen = false
local currentAngle = 0.0
local targetAngle = 0.0
local baseRx, baseRy, baseRz = 0.0, 0.0, 0.0

function OnStart(self)
    baseRx, baseRy, baseRz = self:get_rotation()
    self:set_prompt("OPEN DOOR")
end

function OnInteract(self)
    isOpen = not isOpen
    targetAngle = isOpen and 90.0 or 0.0
    self:set_prompt(isOpen and "CLOSE DOOR" or "OPEN DOOR")
    hela.notify(isOpen and "Door Opened" or "Door Closed", 1.8)
end

function OnUpdate(self, dt)
    local diff = targetAngle - currentAngle
    if math.abs(diff) > 0.1 then
        currentAngle = currentAngle + diff * math.min(1.0, dt * 6.0)
        self:set_rotation(baseRx, baseRy + currentAngle, baseRz)
    end
end
