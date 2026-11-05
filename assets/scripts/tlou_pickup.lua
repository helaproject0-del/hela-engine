-- tlou_pickup.lua : scavengeable item. Look at it and press [E].
-- Names: supplies ("Ammo Box"...), "Keycard" (unlocks the gate) and "Bandage Kit N" (heals 45).
function OnStart(self)
    self:set_prompt("[E] Pick up " .. self:get_name())
end

function OnInteract(self)
    local name = self:get_name()
    local x, y, z = self:get_position()
    if name == "Keycard" then
        hela.save_data("tlou_keycard", 1)
        hela.notify("Checkpoint keycard acquired.", 4)
    elseif string.sub(name, 1, 7) == "Bandage" then
        local player = hela.find("ThirdPersonPlayer")
        if player and player:is_valid() then
            local hp, mx = player:get_health(), player:get_max_health()
            if hp >= mx then
                hela.notify("Health is already full.", 2)
                return
            end
            player:set_health(math.min(mx, hp + 45))
        end
        hela.notify("Used a bandage kit. +45 health", 3)
    else
        hela.notify("Picked up: " .. name, 3)
    end
    hela.play_sound("assets/audio/footsteps/dirt.wav", 0.8, x, y, z)
    self:destroy()
end
