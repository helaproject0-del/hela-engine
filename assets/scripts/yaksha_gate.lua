-- yaksha_gate.lua : the Night Gate. Opens only for one who bears the Relic of Dawn.
local opening = false
local raised = 0
local LIFT = 4.1

function OnStart(self)
    opening = false
    raised = 0
    self:set_prompt("[E] Offer the Relic of Dawn")
end

function OnInteract(self)
    if opening then return end
    if hela.get_global("yak_relic", 0) == 1 or hela.load_data("yak_relic", 0) == 1 then
        opening = true
        hela.notify("The gate drinks the relic's light.  It opens...", 4)
        local x, y, z = self:get_position()
        hela.play_sound("assets/audio/weapons/impact_metal.wav", 0.8, x, y, z)
        hela.camera_shake(0.4)
    else
        hela.notify("Cold stone. Only the Relic of Dawn may pass.", 3)
    end
end

function OnUpdate(self, dt)
    if opening and raised < LIFT then
        local d = math.min(LIFT - raised, 1.15 * dt)
        self:translate(0, d, 0)
        raised = raised + d
        if raised >= LIFT then
            hela.set_global("yak_gate_open", 1)
            hela.notify("The way out is open. Run, guardian.", 4)
        end
    end
end
