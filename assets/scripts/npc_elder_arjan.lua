-- npc_elder_arjan.lua
-- Elder Arjan NPC dialogue trigger and quest initiator

function OnStart(self)
    self:set_prompt(hela.tr("PROMPT_SPEAK", "Press [E] to Speak"))
    hela.load_quest("assets/quests/main_relic_hunt.hela_quest")
end

function OnInteract(self)
    if not hela.is_dialogue_active() then
        hela.save_game()
        hela.start_dialogue("assets/dialogues/elder_arjan.hela_dlg")
    end
end
