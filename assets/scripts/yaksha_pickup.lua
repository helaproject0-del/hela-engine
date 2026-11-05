-- yaksha_pickup.lua : Herbal Pot (heal 40) and the Relic of Dawn.
function OnStart(self)
    self:set_prompt("[E] " .. (self:get_name() or "Take"))
end

function OnInteract(self)
    local name = self:get_name() or ""
    local x, y, z = self:get_position()
    if string.sub(name, 1, 6) == "Herbal" then
        local player = hela.find("ThirdPersonPlayer")
        if player and player:is_valid() then
            local hp, mx = player:get_health(), player:get_max_health()
            if hp >= mx then
                hela.notify("Health is already full.", 2)
                return
            end
            player:set_health(math.min(mx, hp + 40))
        end
        hela.notify("You drink the herbal infusion. +40 health", 3)
    elseif string.sub(name, 1, 5) == "Relic" then
        if hela.get_global("yak_relic", 0) == 1 then
            hela.notify("The Relic of Dawn is already yours.", 2)
            return
        end
        hela.set_global("yak_relic", 1)
        hela.save_data("yak_relic", 1)
        hela.notify("The Relic of Dawn hums in your grasp. Beware what guards the Night Gate.", 5)
        hela.camera_shake(0.5)
        hela.spawn_sparks(x, y + 0.6, z, 30, 1.0, 0.85, 0.3)
    end
    hela.play_sound("assets/audio/footsteps/dirt.wav", 0.8, x, y, z)
    self:destroy()
end
