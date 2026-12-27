#include "VisualFlow.h"
#include "../Scene/Scene.h"
#include "../Renderer/Camera.h"
#include "../Audio/AudioEngine.h"
#include "../Renderer/ParticleSystem.h"
#include <sstream>
#include <algorithm>
#include <cmath>

namespace Hela {

const char* FlowEventToString(FlowEventType type) {
    switch (type) {
        case FlowEventType::OnStart: return "On Start";
        case FlowEventType::OnUpdate: return "On Update";
        case FlowEventType::OnPlayerProximityEnter: return "On Player Proximity Enter";
        case FlowEventType::OnPlayerProximityExit: return "On Player Proximity Exit";
        case FlowEventType::OnInteract: return "On Interact [E]";
        case FlowEventType::OnDamage: return "On Damage";
        case FlowEventType::OnKeyPress: return "On Key Press";
        case FlowEventType::OnTimer: return "On Timer";
    }
    return "On Start";
}

FlowEventType StringToFlowEvent(const std::string& str) {
    if (str == "OnUpdate" || str == "On Update") return FlowEventType::OnUpdate;
    if (str == "OnPlayerProximityEnter" || str == "On Player Proximity Enter") return FlowEventType::OnPlayerProximityEnter;
    if (str == "OnPlayerProximityExit" || str == "On Player Proximity Exit") return FlowEventType::OnPlayerProximityExit;
    if (str == "OnInteract" || str == "On Interact [E]") return FlowEventType::OnInteract;
    if (str == "OnDamage" || str == "On Damage") return FlowEventType::OnDamage;
    if (str == "OnKeyPress" || str == "On Key Press") return FlowEventType::OnKeyPress;
    if (str == "OnTimer" || str == "On Timer") return FlowEventType::OnTimer;
    return FlowEventType::OnStart;
}

const char* FlowConditionToString(FlowConditionType type) {
    switch (type) {
        case FlowConditionType::None: return "None (Always)";
        case FlowConditionType::IfPlayerCloserThan: return "If Player Closer Than";
        case FlowConditionType::IfPlayerFurtherThan: return "If Player Further Than";
        case FlowConditionType::IfHealthLessThan: return "If Health Less Than";
        case FlowConditionType::IfGlobalVariableEquals: return "If Variable Equals";
        case FlowConditionType::IfGlobalVariableGreater: return "If Variable >=";
        case FlowConditionType::IfTriggeredOnce: return "If Not Triggered Yet (One-Shot)";
    }
    return "None (Always)";
}

FlowConditionType StringToFlowCondition(const std::string& str) {
    if (str == "IfPlayerCloserThan" || str == "If Player Closer Than") return FlowConditionType::IfPlayerCloserThan;
    if (str == "IfPlayerFurtherThan" || str == "If Player Further Than") return FlowConditionType::IfPlayerFurtherThan;
    if (str == "IfHealthLessThan" || str == "If Health Less Than") return FlowConditionType::IfHealthLessThan;
    if (str == "IfGlobalVariableEquals" || str == "If Variable Equals") return FlowConditionType::IfGlobalVariableEquals;
    if (str == "IfGlobalVariableGreater" || str == "If Variable >=") return FlowConditionType::IfGlobalVariableGreater;
    if (str == "IfTriggeredOnce" || str == "If Not Triggered Yet (One-Shot)") return FlowConditionType::IfTriggeredOnce;
    return FlowConditionType::None;
}

const char* FlowActionToString(FlowActionType type) {
    switch (type) {
        case FlowActionType::PlaySound: return "Play Sound";
        case FlowActionType::PlayMusic: return "Play Music";
        case FlowActionType::StopMusic: return "Stop Music";
        case FlowActionType::ShowBanner: return "Show Screen Banner";
        case FlowActionType::ShowNotification: return "Show Notification";
        case FlowActionType::SetObjective: return "Set Objective";
        case FlowActionType::AddScore: return "Add Score";
        case FlowActionType::MoveToPosition: return "Move To / Open";
        case FlowActionType::TranslateOffset: return "Translate Offset";
        case FlowActionType::RotateContinuous: return "Rotate Continuous";
        case FlowActionType::LookAtPlayer: return "Look At Player";
        case FlowActionType::PushPlayer: return "Push Player (Jump Pad)";
        case FlowActionType::TeleportPlayer: return "Teleport Player";
        case FlowActionType::DamagePlayer: return "Damage Player";
        case FlowActionType::HealPlayer: return "Heal Player";
        case FlowActionType::SetActorActive: return "Set Actor Active";
        case FlowActionType::DestroyActor: return "Destroy Actor";
        case FlowActionType::ToggleLight: return "Toggle / Set Light";
        case FlowActionType::SpawnExplosion: return "Spawn Explosion VFX";
        case FlowActionType::SpawnSparks: return "Spawn Sparks VFX";
        case FlowActionType::LoadScene: return "Load Level / Scene";
        case FlowActionType::SetGlobalVariable: return "Set Variable";
        case FlowActionType::CameraShake: return "Camera Shake";
        case FlowActionType::PlayCutscene: return "Play Cutscene (.hela_seq)";
        case FlowActionType::StartDialogue: return "Start Dialogue (.hela_dlg)";
        case FlowActionType::StartQuest: return "Start Quest";
        case FlowActionType::AdvanceQuest: return "Advance Quest Objective";
        case FlowActionType::LoadHUDCanvas: return "Load HUD Canvas (.hela_ui)";
        case FlowActionType::SetHUDText: return "Set HUD Text";
        case FlowActionType::SetHUDProgress: return "Set HUD Progress Bar";
        case FlowActionType::SaveCheckpoint: return "Save Checkpoint";
        case FlowActionType::ShowStoryNote: return "Show Story Note";
    }
    return "Show Notification";
}

FlowActionType StringToFlowAction(const std::string& str) {
    if (str == "PlaySound" || str == "Play Sound") return FlowActionType::PlaySound;
    if (str == "PlayMusic" || str == "Play Music") return FlowActionType::PlayMusic;
    if (str == "StopMusic" || str == "Stop Music") return FlowActionType::StopMusic;
    if (str == "ShowBanner" || str == "Show Screen Banner") return FlowActionType::ShowBanner;
    if (str == "ShowNotification" || str == "Show Notification") return FlowActionType::ShowNotification;
    if (str == "SetObjective" || str == "Set Objective") return FlowActionType::SetObjective;
    if (str == "AddScore" || str == "Add Score") return FlowActionType::AddScore;
    if (str == "MoveToPosition" || str == "Move To / Open") return FlowActionType::MoveToPosition;
    if (str == "TranslateOffset" || str == "Translate Offset") return FlowActionType::TranslateOffset;
    if (str == "RotateContinuous" || str == "Rotate Continuous") return FlowActionType::RotateContinuous;
    if (str == "LookAtPlayer" || str == "Look At Player") return FlowActionType::LookAtPlayer;
    if (str == "PushPlayer" || str == "Push Player (Jump Pad)") return FlowActionType::PushPlayer;
    if (str == "TeleportPlayer" || str == "Teleport Player") return FlowActionType::TeleportPlayer;
    if (str == "DamagePlayer" || str == "Damage Player") return FlowActionType::DamagePlayer;
    if (str == "HealPlayer" || str == "Heal Player") return FlowActionType::HealPlayer;
    if (str == "SetActorActive" || str == "Set Actor Active") return FlowActionType::SetActorActive;
    if (str == "DestroyActor" || str == "Destroy Actor") return FlowActionType::DestroyActor;
    if (str == "ToggleLight" || str == "Toggle / Set Light") return FlowActionType::ToggleLight;
    if (str == "SpawnExplosion" || str == "Spawn Explosion VFX") return FlowActionType::SpawnExplosion;
    if (str == "SpawnSparks" || str == "Spawn Sparks VFX") return FlowActionType::SpawnSparks;
    if (str == "LoadScene" || str == "Load Level / Scene") return FlowActionType::LoadScene;
    if (str == "SetGlobalVariable" || str == "Set Variable") return FlowActionType::SetGlobalVariable;
    if (str == "CameraShake" || str == "Camera Shake") return FlowActionType::CameraShake;
    if (str == "PlayCutscene" || str == "Play Cutscene (.hela_seq)") return FlowActionType::PlayCutscene;
    if (str == "StartDialogue" || str == "Start Dialogue (.hela_dlg)") return FlowActionType::StartDialogue;
    if (str == "StartQuest" || str == "Start Quest") return FlowActionType::StartQuest;
    if (str == "AdvanceQuest" || str == "Advance Quest Objective") return FlowActionType::AdvanceQuest;
    if (str == "LoadHUDCanvas" || str == "Load HUD Canvas (.hela_ui)") return FlowActionType::LoadHUDCanvas;
    if (str == "SetHUDText" || str == "Set HUD Text") return FlowActionType::SetHUDText;
    if (str == "SetHUDProgress" || str == "Set HUD Progress Bar") return FlowActionType::SetHUDProgress;
    if (str == "SaveCheckpoint" || str == "Save Checkpoint") return FlowActionType::SaveCheckpoint;
    if (str == "ShowStoryNote" || str == "Show Story Note") return FlowActionType::ShowStoryNote;
    return FlowActionType::ShowNotification;
}

// -----------------------------------------------------------------------------
// Presets (1-Click Blueprint Wizards)
// -----------------------------------------------------------------------------

void VisualFlowComponent::SetupCoinPickup(int score, const std::string& sound) {
    Rules.clear();
    Enabled = true;

    // Rule 1: Pickup Trigger
    FlowRule pickupRule;
    pickupRule.Name = "Coin Collection";
    pickupRule.EventType = FlowEventType::OnPlayerProximityEnter;
    pickupRule.TriggerDistance = 1.35f;
    pickupRule.TriggerOnce = true;

    FlowAction snd;
    snd.Type = FlowActionType::PlaySound;
    snd.StringParam = sound;
    snd.FloatParam = 1.0f;
    pickupRule.Actions.push_back(snd);

    FlowAction sc;
    sc.Type = FlowActionType::AddScore;
    sc.FloatParam = static_cast<float>(score);
    pickupRule.Actions.push_back(sc);

    FlowAction ban;
    ban.Type = FlowActionType::ShowBanner;
    ban.StringParam = "COIN COLLECTED!";
    ban.SubStringParam = "+" + std::to_string(score) + " Points Added";
    ban.VecParam = {1.0f, 0.82f, 0.20f}; // Warm Gold
    pickupRule.Actions.push_back(ban);

    FlowAction vfx;
    vfx.Type = FlowActionType::SpawnSparks;
    vfx.FloatParam = 40.0f;
    vfx.VecParam = {1.0f, 0.85f, 0.3f};
    pickupRule.Actions.push_back(vfx);

    FlowAction dest;
    dest.Type = FlowActionType::DestroyActor;
    dest.FloatParam = 0.05f;
    pickupRule.Actions.push_back(dest);

    Rules.push_back(pickupRule);

    // Rule 2: Continuous Coin Spin & Float
    FlowRule spinRule;
    spinRule.Name = "Continuous Spin";
    spinRule.EventType = FlowEventType::OnUpdate;
    spinRule.TriggerOnce = false;

    FlowAction rot;
    rot.Type = FlowActionType::RotateContinuous;
    rot.VecParam = {0.0f, 100.0f, 0.0f}; // 100 deg/s on Y
    spinRule.Actions.push_back(rot);

    Rules.push_back(spinRule);
}

void VisualFlowComponent::SetupSlidingDoor(float openHeight, float duration, const std::string& sound) {
    Rules.clear();
    Enabled = true;

    FlowRule doorRule;
    doorRule.Name = "Open Door On Interact";
    doorRule.EventType = FlowEventType::OnInteract;
    doorRule.TriggerOnce = true;

    FlowAction snd;
    snd.Type = FlowActionType::PlaySound;
    snd.StringParam = sound;
    snd.FloatParam = 1.0f;
    doorRule.Actions.push_back(snd);

    FlowAction notify;
    notify.Type = FlowActionType::ShowNotification;
    notify.StringParam = "Door Unlocked & Opened";
    notify.FloatParam = 2.5f;
    doorRule.Actions.push_back(notify);

    FlowAction mov;
    mov.Type = FlowActionType::MoveToPosition;
    mov.VecParam = {0.0f, openHeight, 0.0f}; // Relative up
    mov.FloatParam = duration;
    mov.BoolParam = true; // Relative offset
    doorRule.Actions.push_back(mov);

    Rules.push_back(doorRule);
}

void VisualFlowComponent::SetupJumpPad(float bounceForce, const std::string& sound) {
    Rules.clear();
    Enabled = true;

    FlowRule jumpRule;
    jumpRule.Name = "Jump Pad Launch";
    jumpRule.EventType = FlowEventType::OnPlayerProximityEnter;
    jumpRule.TriggerDistance = 1.5f;
    jumpRule.TriggerOnce = false;

    FlowAction snd;
    snd.Type = FlowActionType::PlaySound;
    snd.StringParam = sound;
    snd.FloatParam = 1.0f;
    jumpRule.Actions.push_back(snd);

    FlowAction push;
    push.Type = FlowActionType::PushPlayer;
    push.VecParam = {0.0f, bounceForce, 0.0f};
    jumpRule.Actions.push_back(push);

    FlowAction vfx;
    vfx.Type = FlowActionType::SpawnExplosion;
    vfx.VecParam = {0.2f, 0.75f, 1.0f}; // Cyan blast
    jumpRule.Actions.push_back(vfx);

    FlowAction notify;
    notify.Type = FlowActionType::ShowNotification;
    notify.StringParam = "Jump Pad Activated!";
    notify.FloatParam = 1.5f;
    jumpRule.Actions.push_back(notify);

    Rules.push_back(jumpRule);
}

void VisualFlowComponent::SetupDamageTrap(float damage, const std::string& sound) {
    Rules.clear();
    Enabled = true;

    FlowRule trapRule;
    trapRule.Name = "Spike / Hazard Damage Trap";
    trapRule.EventType = FlowEventType::OnPlayerProximityEnter;
    trapRule.TriggerDistance = 1.6f;
    trapRule.TriggerOnce = false;

    FlowAction snd;
    snd.Type = FlowActionType::PlaySound;
    snd.StringParam = sound;
    snd.FloatParam = 1.0f;
    trapRule.Actions.push_back(snd);

    FlowAction dmg;
    dmg.Type = FlowActionType::DamagePlayer;
    dmg.FloatParam = damage;
    trapRule.Actions.push_back(dmg);

    FlowAction shake;
    shake.Type = FlowActionType::CameraShake;
    shake.FloatParam = 0.45f;
    trapRule.Actions.push_back(shake);

    FlowAction notify;
    notify.Type = FlowActionType::ShowNotification;
    notify.StringParam = "Hazard Triggered! -" + std::to_string(static_cast<int>(damage)) + " HP";
    notify.FloatParam = 2.0f;
    trapRule.Actions.push_back(notify);

    Rules.push_back(trapRule);
}

void VisualFlowComponent::SetupLevelPortal(const std::string& nextScene, const std::string& portalName) {
    Rules.clear();
    Enabled = true;

    FlowRule portalRule;
    portalRule.Name = "Mystic Level Transition";
    portalRule.EventType = FlowEventType::OnPlayerProximityEnter;
    portalRule.TriggerDistance = 2.0f;
    portalRule.TriggerOnce = true;

    FlowAction ban;
    ban.Type = FlowActionType::ShowBanner;
    ban.StringParam = "LEVEL COMPLETE!";
    ban.SubStringParam = "Transporting to " + portalName;
    ban.VecParam = {0.25f, 0.90f, 1.0f};
    portalRule.Actions.push_back(ban);

    FlowAction load;
    load.Type = FlowActionType::LoadScene;
    load.StringParam = nextScene;
    portalRule.Actions.push_back(load);

    Rules.push_back(portalRule);
}

void VisualFlowComponent::SetupSpinner(float yawSpeed) {
    Rules.clear();
    Enabled = true;

    FlowRule spinRule;
    spinRule.Name = "Continuous Rotation";
    spinRule.EventType = FlowEventType::OnUpdate;
    spinRule.TriggerOnce = false;

    FlowAction rot;
    rot.Type = FlowActionType::RotateContinuous;
    rot.VecParam = {0.0f, yawSpeed, 0.0f};
    spinRule.Actions.push_back(rot);

    Rules.push_back(spinRule);
}

void VisualFlowComponent::SetupHorrorLight(float minIntensity, float maxIntensity) {
    Rules.clear();
    Enabled = true;

    FlowRule lightRule;
    lightRule.Name = "Horror Light Flicker";
    lightRule.EventType = FlowEventType::OnTimer;
    lightRule.TimerInterval = 0.12f;
    lightRule.TriggerOnce = false;

    FlowAction tog;
    tog.Type = FlowActionType::ToggleLight;
    tog.FloatParam = (minIntensity + maxIntensity) * 0.5f;
    tog.VecParam = {1.0f, 0.85f, 0.55f}; // Warm incandescent flame
    lightRule.Actions.push_back(tog);

    Rules.push_back(lightRule);
}

void VisualFlowComponent::SetupLockedDoor(const std::string& keyVar, float openHeight, float duration, const std::string& sound) {
    Rules.clear();
    Enabled = true;

    FlowRule unlockRule;
    unlockRule.Name = "Unlock & Open Door";
    unlockRule.EventType = FlowEventType::OnInteract;
    unlockRule.ConditionType = FlowConditionType::IfGlobalVariableGreater;
    unlockRule.ConditionVar = keyVar;
    unlockRule.ConditionValue = 1.0f;
    unlockRule.TriggerOnce = true;
    unlockRule.CanvasPos = {80.0f, 80.0f};

    FlowAction snd;
    snd.Type = FlowActionType::PlaySound;
    snd.StringParam = sound;
    snd.FloatParam = 1.0f;
    unlockRule.Actions.push_back(snd);

    FlowAction notify;
    notify.Type = FlowActionType::ShowNotification;
    notify.StringParam = "Door Unlocked!";
    notify.FloatParam = 2.5f;
    unlockRule.Actions.push_back(notify);

    FlowAction mov;
    mov.Type = FlowActionType::MoveToPosition;
    mov.VecParam = {0.0f, openHeight, 0.0f};
    mov.FloatParam = duration;
    mov.BoolParam = true;
    unlockRule.Actions.push_back(mov);

    Rules.push_back(unlockRule);

    FlowRule lockedRule;
    lockedRule.Name = "Door Locked Feedback";
    lockedRule.EventType = FlowEventType::OnInteract;
    lockedRule.ConditionType = FlowConditionType::IfGlobalVariableEquals;
    lockedRule.ConditionVar = keyVar;
    lockedRule.ConditionValue = 0.0f;
    lockedRule.TriggerOnce = false;
    lockedRule.CanvasPos = {80.0f, 260.0f};

    FlowAction lockMsg;
    lockMsg.Type = FlowActionType::ShowNotification;
    lockMsg.StringParam = "Locked! Find the key (" + keyVar + ") first.";
    lockMsg.FloatParam = 2.5f;
    lockedRule.Actions.push_back(lockMsg);

    Rules.push_back(lockedRule);
}

void VisualFlowComponent::SetupKeyPickup(const std::string& keyVar, const std::string& keyLabel, const std::string& sound) {
    Rules.clear();
    Enabled = true;

    FlowRule keyRule;
    keyRule.Name = "Pick Up " + keyLabel;
    keyRule.EventType = FlowEventType::OnInteract;
    keyRule.TriggerOnce = true;
    keyRule.CanvasPos = {80.0f, 80.0f};

    FlowAction setVar;
    setVar.Type = FlowActionType::SetGlobalVariable;
    setVar.StringParam = keyVar;
    setVar.FloatParam = 1.0f;
    keyRule.Actions.push_back(setVar);

    FlowAction snd;
    snd.Type = FlowActionType::PlaySound;
    snd.StringParam = sound;
    snd.FloatParam = 1.0f;
    keyRule.Actions.push_back(snd);

    FlowAction notify;
    notify.Type = FlowActionType::ShowNotification;
    notify.StringParam = "Picked up: " + keyLabel;
    notify.FloatParam = 3.0f;
    keyRule.Actions.push_back(notify);

    FlowAction sparks;
    sparks.Type = FlowActionType::SpawnSparks;
    sparks.FloatParam = 32.0f;
    sparks.VecParam = {1.0f, 0.85f, 0.25f};
    keyRule.Actions.push_back(sparks);

    FlowAction del;
    del.Type = FlowActionType::DestroyActor;
    keyRule.Actions.push_back(del);

    Rules.push_back(keyRule);
}

void VisualFlowComponent::SetupStoryNote(const std::string& title, const std::string& body) {
    Rules.clear();
    Enabled = true;

    FlowRule noteRule;
    noteRule.Name = "Read Story Note";
    noteRule.EventType = FlowEventType::OnInteract;
    noteRule.TriggerOnce = false;
    noteRule.CanvasPos = {80.0f, 80.0f};

    FlowAction showNote;
    showNote.Type = FlowActionType::ShowStoryNote;
    showNote.StringParam = title;
    showNote.SubStringParam = body;
    noteRule.Actions.push_back(showNote);

    Rules.push_back(noteRule);
}

void VisualFlowComponent::SetupCutsceneTrigger(const std::string& seqPath, float triggerDistance) {
    Rules.clear();
    Enabled = true;

    FlowRule cutRule;
    cutRule.Name = "Trigger Cutscene";
    cutRule.EventType = FlowEventType::OnPlayerProximityEnter;
    cutRule.TriggerDistance = triggerDistance;
    cutRule.TriggerOnce = true;
    cutRule.CanvasPos = {80.0f, 80.0f};

    FlowAction play;
    play.Type = FlowActionType::PlayCutscene;
    play.StringParam = seqPath;
    cutRule.Actions.push_back(play);

    Rules.push_back(cutRule);
}

void VisualFlowComponent::SetupDialogueNPC(const std::string& dlgPath, const std::string& startNode) {
    Rules.clear();
    Enabled = true;

    FlowRule talkRule;
    talkRule.Name = "Talk to NPC";
    talkRule.EventType = FlowEventType::OnInteract;
    talkRule.TriggerOnce = false;
    talkRule.CanvasPos = {80.0f, 80.0f};

    FlowAction face;
    face.Type = FlowActionType::LookAtPlayer;
    talkRule.Actions.push_back(face);

    FlowAction dlg;
    dlg.Type = FlowActionType::StartDialogue;
    dlg.StringParam = dlgPath;
    dlg.SubStringParam = startNode;
    talkRule.Actions.push_back(dlg);

    Rules.push_back(talkRule);
}

void VisualFlowComponent::SetupCheckpointBeacon(const std::string& message, float triggerDistance) {
    Rules.clear();
    Enabled = true;

    FlowRule cpRule;
    cpRule.Name = "Auto-Save Checkpoint";
    cpRule.EventType = FlowEventType::OnPlayerProximityEnter;
    cpRule.TriggerDistance = triggerDistance;
    cpRule.TriggerOnce = true;
    cpRule.CanvasPos = {80.0f, 80.0f};

    FlowAction saveCp;
    saveCp.Type = FlowActionType::SaveCheckpoint;
    saveCp.StringParam = message;
    cpRule.Actions.push_back(saveCp);

    FlowAction ban;
    ban.Type = FlowActionType::ShowBanner;
    ban.StringParam = "CHECKPOINT";
    ban.SubStringParam = message;
    ban.VecParam = {0.25f, 0.95f, 0.55f};
    cpRule.Actions.push_back(ban);

    FlowAction sparks;
    sparks.Type = FlowActionType::SpawnSparks;
    sparks.FloatParam = 36.0f;
    sparks.VecParam = {0.25f, 0.95f, 0.55f};
    cpRule.Actions.push_back(sparks);

    Rules.push_back(cpRule);
}

// -----------------------------------------------------------------------------
// Lua Code Generation
// -----------------------------------------------------------------------------

std::string VisualFlowComponent::GenerateLuaScript() const {
    std::ostringstream ss;
    ss << "-- =====================================================================\n";
    ss << "-- Auto-generated by HELA Visual Flow (Blueprint Lite)\n";
    ss << "-- Instant Game Logic for beginners and learners\n";
    ss << "-- =====================================================================\n\n";
    ss << "local hasTriggered = {}\n\n";

    ss << "function OnStart(self)\n";
    for (size_t r = 0; r < Rules.size(); ++r) {
        if (!Rules[r].Enabled) continue;
        if (Rules[r].EventType == FlowEventType::OnStart) {
            ss << "    -- Rule: " << Rules[r].Name << "\n";
            for (const auto& a : Rules[r].Actions) {
                if (a.Type == FlowActionType::PlaySound) {
                    ss << "    hela.play_sound(\"" << a.StringParam << "\", " << a.FloatParam << ")\n";
                } else if (a.Type == FlowActionType::ShowNotification) {
                    ss << "    hela.notify(\"" << a.StringParam << "\", " << a.FloatParam << ")\n";
                } else if (a.Type == FlowActionType::ShowBanner) {
                    ss << "    hela.ui_banner(\"" << a.StringParam << "\", \"" << a.SubStringParam << "\")\n";
                }
            }
        }
    }
    ss << "end\n\n";

    ss << "function OnUpdate(self, dt)\n";
    for (size_t r = 0; r < Rules.size(); ++r) {
        if (!Rules[r].Enabled) continue;
        const auto& rule = Rules[r];

        if (rule.EventType == FlowEventType::OnUpdate) {
            ss << "    -- Continuous: " << rule.Name << "\n";
            for (const auto& a : rule.Actions) {
                if (a.Type == FlowActionType::RotateContinuous) {
                    ss << "    self:rotate(" << a.VecParam.x << " * dt, " << a.VecParam.y << " * dt, " << a.VecParam.z << " * dt)\n";
                }
            }
        } else if (rule.EventType == FlowEventType::OnPlayerProximityEnter) {
            ss << "    -- Proximity Check: " << rule.Name << "\n";
            ss << "    local px, py, pz = hela.player_position()\n";
            ss << "    local x, y, z = self:get_position()\n";
            ss << "    local dx, dy, dz = px - x, py - y, pz - z\n";
            ss << "    local dist = math.sqrt(dx*dx + dy*dy + dz*dz)\n";
            ss << "    if dist <= " << rule.TriggerDistance;
            if (rule.TriggerOnce) {
                ss << " and not hasTriggered[" << r << "]";
            }
            ss << " then\n";
            if (rule.TriggerOnce) {
                ss << "        hasTriggered[" << r << "] = true\n";
            }
            for (const auto& a : rule.Actions) {
                if (a.Type == FlowActionType::PlaySound) {
                    ss << "        hela.play_sound(\"" << a.StringParam << "\", " << a.FloatParam << ")\n";
                } else if (a.Type == FlowActionType::AddScore) {
                    ss << "        hela.set_global(\"Score\", hela.get_global(\"Score\", 0) + " << a.FloatParam << ")\n";
                } else if (a.Type == FlowActionType::ShowBanner) {
                    ss << "        hela.ui_banner(\"" << a.StringParam << "\", \"" << a.SubStringParam << "\")\n";
                } else if (a.Type == FlowActionType::PushPlayer) {
                    ss << "        hela.push_player(" << a.VecParam.x << ", " << a.VecParam.y << ", " << a.VecParam.z << ")\n";
                } else if (a.Type == FlowActionType::DamagePlayer) {
                    ss << "        hela.set_global(\"PlayerHealth\", math.max(0, hela.get_global(\"PlayerHealth\", 100) - " << a.FloatParam << "))\n";
                } else if (a.Type == FlowActionType::CameraShake) {
                    ss << "        hela.camera_shake(" << a.FloatParam << ")\n";
                } else if (a.Type == FlowActionType::DestroyActor) {
                    ss << "        self:destroy()\n";
                } else if (a.Type == FlowActionType::LoadScene) {
                    ss << "        hela.load_scene(\"" << a.StringParam << "\")\n";
                } else if (a.Type == FlowActionType::SetGlobalVariable) {
                    ss << "        hela.set_global(\"" << a.StringParam << "\", " << a.FloatParam << ")\n";
                } else if (a.Type == FlowActionType::PlayCutscene) {
                    ss << "        hela.play_cutscene(\"" << a.StringParam << "\")\n";
                } else if (a.Type == FlowActionType::StartDialogue) {
                    ss << "        hela.start_dialogue(\"" << a.StringParam << "\", \"" << a.SubStringParam << "\")\n";
                } else if (a.Type == FlowActionType::StartQuest) {
                    ss << "        hela.start_quest(\"" << a.StringParam << "\")\n";
                } else if (a.Type == FlowActionType::AdvanceQuest) {
                    ss << "        hela.advance_quest(\"" << a.StringParam << "\", \"" << a.SubStringParam << "\", " << a.FloatParam << ")\n";
                } else if (a.Type == FlowActionType::LoadHUDCanvas) {
                    ss << "        hela.load_hud(\"" << a.StringParam << "\")\n";
                } else if (a.Type == FlowActionType::SetHUDText) {
                    ss << "        hela.ui_set_text(\"" << a.StringParam << "\", \"" << a.SubStringParam << "\")\n";
                } else if (a.Type == FlowActionType::SetHUDProgress) {
                    ss << "        hela.ui_set_value(\"" << a.StringParam << "\", " << a.FloatParam << ")\n";
                } else if (a.Type == FlowActionType::SaveCheckpoint) {
                    ss << "        hela.save_checkpoint()\n";
                } else if (a.Type == FlowActionType::ShowStoryNote) {
                    ss << "        hela.show_note(\"" << a.StringParam << "\", \"" << a.SubStringParam << "\")\n";
                }
            }
            ss << "    end\n";
        }
    }
    ss << "end\n\n";

    ss << "function OnInteract(self)\n";
    for (size_t r = 0; r < Rules.size(); ++r) {
        if (!Rules[r].Enabled || Rules[r].EventType != FlowEventType::OnInteract) continue;
        ss << "    -- Interact: " << Rules[r].Name << "\n";
        if (Rules[r].TriggerOnce) {
            ss << "    if hasTriggered[" << r << "] then return end\n";
            ss << "    hasTriggered[" << r << "] = true\n";
        }
        for (const auto& a : Rules[r].Actions) {
            if (a.Type == FlowActionType::PlaySound) {
                ss << "    hela.play_sound(\"" << a.StringParam << "\", " << a.FloatParam << ")\n";
            } else if (a.Type == FlowActionType::ShowNotification) {
                ss << "    hela.notify(\"" << a.StringParam << "\", " << a.FloatParam << ")\n";
            } else if (a.Type == FlowActionType::MoveToPosition) {
                ss << "    self:translate(" << a.VecParam.x << ", " << a.VecParam.y << ", " << a.VecParam.z << ")\n";
            } else if (a.Type == FlowActionType::SetGlobalVariable) {
                ss << "    hela.set_global(\"" << a.StringParam << "\", " << a.FloatParam << ")\n";
            } else if (a.Type == FlowActionType::PlayCutscene) {
                ss << "    hela.play_cutscene(\"" << a.StringParam << "\")\n";
            } else if (a.Type == FlowActionType::StartDialogue) {
                ss << "    hela.start_dialogue(\"" << a.StringParam << "\", \"" << a.SubStringParam << "\")\n";
            } else if (a.Type == FlowActionType::StartQuest) {
                ss << "    hela.start_quest(\"" << a.StringParam << "\")\n";
            } else if (a.Type == FlowActionType::AdvanceQuest) {
                ss << "    hela.advance_quest(\"" << a.StringParam << "\", \"" << a.SubStringParam << "\", " << a.FloatParam << ")\n";
            } else if (a.Type == FlowActionType::LoadHUDCanvas) {
                ss << "    hela.load_hud(\"" << a.StringParam << "\")\n";
            } else if (a.Type == FlowActionType::SetHUDText) {
                ss << "    hela.ui_set_text(\"" << a.StringParam << "\", \"" << a.SubStringParam << "\")\n";
            } else if (a.Type == FlowActionType::SetHUDProgress) {
                ss << "    hela.ui_set_value(\"" << a.StringParam << "\", " << a.FloatParam << ")\n";
            } else if (a.Type == FlowActionType::SaveCheckpoint) {
                ss << "    hela.save_checkpoint()\n";
            } else if (a.Type == FlowActionType::ShowStoryNote) {
                ss << "    hela.show_note(\"" << a.StringParam << "\", \"" << a.SubStringParam << "\")\n";
            }
        }
    }
    ss << "end\n";

    return ss.str();
}

// -----------------------------------------------------------------------------
// Runtime System Evaluation
// -----------------------------------------------------------------------------

void VisualFlowSystem::OnStart(Scene& scene) {
    for (auto& ent : scene.GetEntities()) {
        if (!ent.HasVisualFlow || !ent.VisualFlow.Enabled) continue;
        for (auto& rule : ent.VisualFlow.Rules) {
            rule.HasTriggered = false;
            rule.InsideProximity = false;
            rule.TimerElapsed = 0.0f;
            for (auto& act : rule.Actions) {
                act.IsAnimating = false;
                act.AnimTimer = 0.0f;
            }
        }
    }
}

void VisualFlowSystem::ExecuteRule(Scene& scene, uint32_t entityID, FlowRule& rule, Camera3D& camera, AudioEngine* audio, ParticleSystem* particles) {
    if (!rule.Enabled) return;
    if (rule.TriggerOnce && rule.HasTriggered) return;

    EntityRecord* rec = scene.FindRecord(entityID);
    if (!rec) return;

    // Condition Check
    if (rule.ConditionType == FlowConditionType::IfPlayerCloserThan) {
        Vec3 diff = rec->Transform.Position - camera.GetPlayerPosition();
        float dist = diff.Length();
        if (dist >= rule.ConditionValue) return;
    } else if (rule.ConditionType == FlowConditionType::IfPlayerFurtherThan) {
        Vec3 diff = rec->Transform.Position - camera.GetPlayerPosition();
        float dist = diff.Length();
        if (dist <= rule.ConditionValue) return;
    } else if (rule.ConditionType == FlowConditionType::IfHealthLessThan) {
        if (rec->Health >= rule.ConditionValue) return;
    } else if (rule.ConditionType == FlowConditionType::IfGlobalVariableEquals) {
        const float cur = scene.GetGlobalVar(rule.ConditionVar, 0.0f);
        if (std::fabs(cur - rule.ConditionValue) > 1e-4f) return;
    } else if (rule.ConditionType == FlowConditionType::IfGlobalVariableGreater) {
        const float cur = scene.GetGlobalVar(rule.ConditionVar, 0.0f);
        if (cur < rule.ConditionValue) return;
    } else if (rule.ConditionType == FlowConditionType::IfTriggeredOnce) {
        if (rule.HasTriggered) return;
    }

    rule.HasTriggered = true;

    // Execute Actions
    for (auto& act : rule.Actions) {
        switch (act.Type) {
            case FlowActionType::PlaySound: {
                if (audio && !act.StringParam.empty()) {
                    audio->PlaySoundFile3D(act.StringParam, rec->Transform.Position, act.FloatParam);
                }
                break;
            }
            case FlowActionType::PlayMusic: {
                if (audio && !act.StringParam.empty()) {
                    audio->PlayMusicFile(act.StringParam, act.FloatParam, act.BoolParam);
                }
                break;
            }
            case FlowActionType::StopMusic: {
                if (audio) {
                    audio->StopMusic();
                }
                break;
            }
            case FlowActionType::ShowBanner: {
                GameUICommand cmd;
                cmd.Type = GameUICommandType::Banner;
                cmd.Text = act.StringParam;
                cmd.SubText = act.SubStringParam;
                cmd.Color = Vec4(act.VecParam.x, act.VecParam.y, act.VecParam.z, 1.0f);
                scene.AddUICommand(cmd);
                break;
            }
            case FlowActionType::ShowNotification: {
                scene.SetNotification(act.StringParam, act.FloatParam > 0.0f ? act.FloatParam : 3.0f);
                break;
            }
            case FlowActionType::SetObjective: {
                scene.SetNotification("OBJECTIVE: " + act.StringParam, 6.0f);
                break;
            }
            case FlowActionType::AddScore: {
                const float nextScore = scene.GetGlobalVar("Score", 0.0f) + act.FloatParam;
                scene.SetGlobalVar("Score", nextScore);
                scene.SetNotification("+" + std::to_string(static_cast<int>(act.FloatParam)) + " SCORE", 2.0f);
                break;
            }
            case FlowActionType::MoveToPosition: {
                act.IsAnimating = true;
                act.AnimTimer = 0.0f;
                act.AnimDuration = std::max(0.01f, act.FloatParam);
                act.StartPos = rec->Transform.Position;
                if (act.BoolParam) {
                    // Relative offset
                    act.TargetPos = rec->Transform.Position + act.VecParam;
                } else {
                    // Absolute world target
                    act.TargetPos = act.VecParam;
                }
                break;
            }
            case FlowActionType::TranslateOffset: {
                rec->Transform.Position = rec->Transform.Position + act.VecParam;
                break;
            }
            case FlowActionType::RotateContinuous: {
                // Handled in per-frame update
                break;
            }
            case FlowActionType::LookAtPlayer: {
                Vec3 toPlayer = camera.GetPlayerPosition() - rec->Transform.Position;
                float yaw = ToDegrees(std::atan2(toPlayer.x, toPlayer.z));
                rec->Transform.Rotation.y = yaw;
                break;
            }
            case FlowActionType::PushPlayer: {
                camera.AddPlayerImpulse(act.VecParam);
                break;
            }
            case FlowActionType::TeleportPlayer: {
                camera.SetPlayerFeetPosition(act.VecParam);
                break;
            }
            case FlowActionType::DamagePlayer: {
                camera.AddScreenShake(0.5f);
                break;
            }
            case FlowActionType::HealPlayer: {
                scene.SetNotification("Health Restored +" + std::to_string(static_cast<int>(act.FloatParam)), 2.5f);
                break;
            }
            case FlowActionType::SetActorActive: {
                rec->Tag.Active = act.BoolParam;
                break;
            }
            case FlowActionType::DestroyActor: {
                scene.DestroyEntity(Entity(entityID, &scene));
                return; // Entity destroyed, halt subsequent actions
            }
            case FlowActionType::ToggleLight: {
                if (rec->HasPointLight) {
                    rec->PointLight.Intensity = act.FloatParam;
                    if (act.VecParam.LengthSquared() > 0.01f) {
                        rec->PointLight.Color = act.VecParam;
                    }
                }
                break;
            }
            case FlowActionType::SpawnExplosion: {
                if (particles) {
                    Vec4 vfxCol = (act.VecParam.LengthSquared() > 0.01f)
                        ? Vec4(act.VecParam.x, act.VecParam.y, act.VecParam.z, 1.0f)
                        : Vec4(1.0f, 0.65f, 0.2f, 1.0f);
                    particles->SpawnImpactSparks(rec->Transform.Position, Vec3(0.0f, 1.0f, 0.0f), vfxCol, 45);
                    particles->SpawnShockwaveRing(rec->Transform.Position, Vec3(0.0f, 1.0f, 0.0f), vfxCol);
                }
                break;
            }
            case FlowActionType::SpawnSparks: {
                if (particles) {
                    Vec4 vfxCol = (act.VecParam.LengthSquared() > 0.01f)
                        ? Vec4(act.VecParam.x, act.VecParam.y, act.VecParam.z, 1.0f)
                        : Vec4(1.0f, 0.85f, 0.3f, 1.0f);
                    int count = static_cast<int>(act.FloatParam > 0.0f ? act.FloatParam : 30.0f);
                    particles->SpawnImpactSparks(rec->Transform.Position, Vec3(0.0f, 1.0f, 0.0f), vfxCol, count);
                }
                break;
            }
            case FlowActionType::LoadScene: {
                if (!act.StringParam.empty()) {
                    scene.RequestLoadScene(act.StringParam);
                }
                break;
            }
            case FlowActionType::SetGlobalVariable: {
                if (!act.StringParam.empty()) {
                    scene.SetGlobalVar(act.StringParam, act.FloatParam);
                    scene.SetFlag(act.StringParam, std::fabs(act.FloatParam) > 1e-5f);
                }
                break;
            }
            case FlowActionType::CameraShake: {
                camera.AddScreenShake(act.FloatParam > 0.0f ? act.FloatParam : 0.4f);
                break;
            }
            case FlowActionType::PlayCutscene: {
                if (!act.StringParam.empty()) {
                    scene.QueueTriggerEvent(TriggerAction::PlayCutscene, "", act.StringParam, "", entityID, rec->Transform.Position);
                }
                break;
            }
            case FlowActionType::StartDialogue: {
                if (!act.StringParam.empty()) {
                    scene.QueueTriggerEvent(TriggerAction::StartDialogue, "", act.StringParam, act.SubStringParam, entityID, rec->Transform.Position);
                }
                break;
            }
            case FlowActionType::StartQuest: {
                if (!act.StringParam.empty()) {
                    scene.QueueTriggerEvent(TriggerAction::StartQuest, "", act.StringParam, act.SubStringParam, entityID, rec->Transform.Position);
                }
                break;
            }
            case FlowActionType::AdvanceQuest: {
                if (!act.StringParam.empty()) {
                    const int delta = std::max(1, static_cast<int>(std::lround(act.FloatParam)));
                    scene.QueueTriggerEvent(TriggerAction::AdvanceQuest, std::to_string(delta), act.StringParam, act.SubStringParam, entityID, rec->Transform.Position);
                }
                break;
            }
            case FlowActionType::LoadHUDCanvas: {
                if (!act.StringParam.empty()) {
                    scene.GetHUDCanvas().Load(act.StringParam);
                }
                scene.SetHUDCanvasEnabled(act.BoolParam);
                break;
            }
            case FlowActionType::SetHUDText: {
                if (!act.StringParam.empty()) {
                    scene.GetHUDCanvas().SetElementText(act.StringParam, act.SubStringParam);
                }
                break;
            }
            case FlowActionType::SetHUDProgress: {
                if (!act.StringParam.empty()) {
                    scene.GetHUDCanvas().SetElementValue(act.StringParam, std::clamp(act.FloatParam, 0.0f, 1.0f));
                }
                break;
            }
            case FlowActionType::SaveCheckpoint: {
                const std::string msg = act.StringParam.empty() ? "CHECKPOINT SAVED" : act.StringParam;
                scene.QueueTriggerEvent(TriggerAction::Checkpoint, msg, "", "", entityID, rec->Transform.Position);
                break;
            }
            case FlowActionType::ShowStoryNote: {
                const std::string title = act.StringParam.empty() ? "Note" : act.StringParam;
                scene.SetFlag("NoteRead_" + title, true);
                scene.QueueTriggerEvent(TriggerAction::ShowStoryNote, title, "", act.SubStringParam, entityID, rec->Transform.Position);
                break;
            }
        }
    }
}

void VisualFlowSystem::OnUpdate(Scene& scene, float deltaTime, Camera3D& camera, AudioEngine* audio, ParticleSystem* particles) {
    if (!scene.IsPlaying()) return;

    Vec3 playerPos = camera.GetPlayerPosition();

    // Iterate over entities snapshot to safely handle additions/deletions
    auto entities = scene.GetEntities();
    for (const auto& ent : entities) {
        if (!ent.Tag.Active || !ent.HasVisualFlow || !ent.VisualFlow.Enabled) continue;

        EntityRecord* rec = scene.FindRecord(ent.ID);
        if (!rec) continue;

        for (auto& rule : rec->VisualFlow.Rules) {
            if (!rule.Enabled) continue;

            // 1. Process continuous MoveTo animations
            for (auto& act : rule.Actions) {
                if (act.Type == FlowActionType::MoveToPosition && act.IsAnimating) {
                    act.AnimTimer += deltaTime;
                    float t = std::clamp(act.AnimTimer / act.AnimDuration, 0.0f, 1.0f);
                    // Smoothstep interpolation (3t^2 - 2t^3)
                    float smoothT = t * t * (3.0f - 2.0f * t);
                    rec->Transform.Position = rec->Transform.Position + (act.TargetPos - rec->Transform.Position) * (smoothT);
                    if (t >= 1.0f) {
                        rec->Transform.Position = act.TargetPos;
                        act.IsAnimating = false;
                    }
                } else if (act.Type == FlowActionType::RotateContinuous) {
                    rec->Transform.Rotation = rec->Transform.Rotation + act.VecParam * deltaTime;
                }
            }

            // 2. OnUpdate Event
            if (rule.EventType == FlowEventType::OnUpdate) {
                ExecuteRule(scene, ent.ID, rule, camera, audio, particles);
            }

            // 3. OnTimer Event
            else if (rule.EventType == FlowEventType::OnTimer) {
                rule.TimerElapsed += deltaTime;
                if (rule.TimerElapsed >= rule.TimerInterval) {
                    rule.TimerElapsed = 0.0f;
                    ExecuteRule(scene, ent.ID, rule, camera, audio, particles);
                }
            }

            // 4. Proximity Events
            else if (rule.EventType == FlowEventType::OnPlayerProximityEnter ||
                     rule.EventType == FlowEventType::OnPlayerProximityExit) {
                Vec3 diff = rec->Transform.Position - playerPos;
                float dist = diff.Length();
                bool isInside = (dist <= rule.TriggerDistance);

                if (isInside && !rule.InsideProximity) {
                    rule.InsideProximity = true;
                    if (rule.EventType == FlowEventType::OnPlayerProximityEnter) {
                        ExecuteRule(scene, ent.ID, rule, camera, audio, particles);
                    }
                } else if (!isInside && rule.InsideProximity) {
                    rule.InsideProximity = false;
                    if (rule.EventType == FlowEventType::OnPlayerProximityExit) {
                        ExecuteRule(scene, ent.ID, rule, camera, audio, particles);
                    }
                }
            }
        }
    }
}

void VisualFlowSystem::OnInteract(Scene& scene, uint32_t entityID, Camera3D& camera, AudioEngine* audio, ParticleSystem* particles) {
    if (!scene.IsPlaying()) return;

    EntityRecord* rec = scene.FindRecord(entityID);
    if (!rec || !rec->HasVisualFlow || !rec->VisualFlow.Enabled) return;

    for (auto& rule : rec->VisualFlow.Rules) {
        if (!rule.Enabled || rule.EventType != FlowEventType::OnInteract) continue;
        ExecuteRule(scene, entityID, rule, camera, audio, particles);
    }
}

void VisualFlowSystem::OnDamage(Scene& scene, uint32_t entityID, float /*amount*/, Camera3D& camera, AudioEngine* audio, ParticleSystem* particles) {
    if (!scene.IsPlaying()) return;

    EntityRecord* rec = scene.FindRecord(entityID);
    if (!rec || !rec->HasVisualFlow || !rec->VisualFlow.Enabled) return;

    for (auto& rule : rec->VisualFlow.Rules) {
        if (!rule.Enabled || rule.EventType != FlowEventType::OnDamage) continue;
        ExecuteRule(scene, entityID, rule, camera, audio, particles);
    }
}

} // namespace Hela
