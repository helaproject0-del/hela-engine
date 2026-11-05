-- destructible_crate.lua
-- Attach to any crate, barrel, or custom enemy entity!
-- Automatically reacts when shot or damaged via OnDamage(self, amount, remainingHp).

local flashTimer = 0.0

function OnStart(self)
    self:set_max_health(150)
    self:set_health(150)
end

function OnDamage(self, amount, remainingHp)
    flashTimer = 0.20
    self:set_emissive(3.5)

    if remainingHp <= 0 then
        hela.notify(self:get_name() .. " DESTROYED!", 2.5)
        self:set_active(false)
    else
        hela.notify(string.format("%s hit for %.0f DMG (%.0f HP left)", self:get_name(), amount, remainingHp), 1.5)
    end
end

function OnUpdate(self, dt)
    if flashTimer > 0.0 then
        flashTimer = flashTimer - dt
        if flashTimer <= 0.0 then
            self:set_emissive(0.0)
        end
    end
end
