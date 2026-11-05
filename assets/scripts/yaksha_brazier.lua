-- yaksha_brazier.lua : kindle one of the three Sun Braziers (Anura / Beta / Gamma).
-- Sets the in-memory blackboard flag hela.get_global("yak_braz_<key>") used by yaksha_director.lua.
function OnStart(self)
    self:set_prompt("[E] Kindle the Sun Brazier")
end

local function brazier_key(self)
    local name = self:get_name() or ""
    return string.lower(string.match(name, "%S+$") or "anura")
end

function OnInteract(self)
    local key = brazier_key(self)
    if hela.get_global("yak_braz_" .. key, 0) == 1 then
        hela.notify("This brazier already burns bright.", 2)
        return
    end
    hela.set_global("yak_braz_" .. key, 1)
    local x, y, z = self:get_position()
    hela.spawn_sparks(x, y + 1.1, z, 26, 0.9, 0.85, 0.25)
    hela.play_sound("assets/audio/weapons/impact_metal.wav", 0.75, x, y, z)
    hela.camera_shake(0.35)
    local lit = hela.get_global("yak_braz_anura", 0) + hela.get_global("yak_braz_beta", 0) + hela.get_global("yak_braz_gamma", 0)
    if lit >= 3 then
        hela.notify("The third flame answers. The hollow itself seems to sigh.", 4)
    else
        hela.notify(string.format("The brazier roars to life.  %d / 3", lit), 3)
    end
end
