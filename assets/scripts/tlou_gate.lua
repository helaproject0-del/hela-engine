-- tlou_gate.lua : checkpoint gate. Needs the keycard (picked up in the apartment block).
local opening = false
local raised = 0
local LIFT = 3.6

function OnStart(self)
    opening = false
    raised = 0
    self:set_prompt("[E] Use keycard reader")
end

function OnInteract(self)
    if opening then return end
    if hela.load_data("tlou_keycard", 0) == 1 then
        opening = true
        hela.notify("Access granted. Gate opening...", 4)
        local x, y, z = self:get_position()
        hela.play_sound("assets/audio/weapons/impact_metal.wav", 0.7, x, y, z)
    else
        hela.notify("Locked. You need the checkpoint keycard.", 3)
    end
end

function OnUpdate(self, dt)
    if opening and raised < LIFT then
        local d = math.min(LIFT - raised, 1.1 * dt)
        self:translate(0, d, 0)
        raised = raised + d
        if raised >= LIFT then
            hela.save_data("tlou_gate_open", 1)
        end
    end
end
