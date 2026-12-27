#include <filesystem>
#include "ScriptEngine.h"
#include "../Core/AppPaths.h"
#include "../Core/Log.h"
#include "../Scene/Scene.h"
#include "../Scene/SceneSerializer.h"
#include "../Renderer/Camera.h"
#include "../Renderer/Renderer.h"
#include "../Renderer/ParticleSystem.h"
#include "../Physics/PhysicsEngine.h"
#include "../Audio/AudioEngine.h"
#include "../Core/Input.h"
#include "../Core/KeyBindings.h"
#include "../Core/Window.h"
#include "../Renderer/PostProcessing.h"
#include "../Renderer/Model.h"
#include "../Renderer/Character.h"
#include "../Renderer/CinematicSequencer.h"
#include "../Animation/AnimationSystem.h"
#include "../Gameplay/DialogueSystem.h"
#include "../Gameplay/QuestSystem.h"
#include "../Gameplay/GameplayManager.h"
#include "../Combat/CombatSystem.h"
#include "../Combat/SurvivalSystem.h"
#include "../Core/Localization.h"
#include "../Core/Engine.h"
#include "../Procedural/ProceduralBiomeGenerator.h"
#include "../Procedural/WaveFunctionCollapse.h"

extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <unordered_map>

namespace Hela {

namespace {

ScriptEngine* g_Engine = nullptr;   // the engine currently executing Lua (single active host)

constexpr const char* kEntityMeta = "HelaEntity";

int KeyFromName(std::string n) {
    const int code = Input::CodeFromName(n);
    if (code >= 0 && code < INPUT_MOUSE_CODE_OFFSET) return code;
    return -1;
}

EntityRecord* RecordFromSelf(lua_State* L, int idx) {
    if (!g_Engine || !g_Engine->GetScene()) return nullptr;
    luaL_checktype(L, idx, LUA_TTABLE);
    lua_getfield(L, idx, "id");
    const lua_Integer id = lua_tointeger(L, -1);
    lua_pop(L, 1);
    if (id <= 0) return nullptr;
    return g_Engine->GetScene()->FindRecord(static_cast<uint32_t>(id));
}

void PushEntityTable(lua_State* L, uint32_t id) {
    lua_createtable(L, 0, 1);
    lua_pushinteger(L, static_cast<lua_Integer>(id));
    lua_setfield(L, -2, "id");
    luaL_setmetatable(L, kEntityMeta);
}

int PushVec3(lua_State* L, const Vec3& v) {
    lua_pushnumber(L, v.x); lua_pushnumber(L, v.y); lua_pushnumber(L, v.z);
    return 3;
}

// ---- Entity methods ---------------------------------------------------------
int E_GetPosition(lua_State* L) { auto* r = RecordFromSelf(L, 1); return r ? PushVec3(L, r->Transform.Position) : 0; }
int E_GetRotation(lua_State* L) { auto* r = RecordFromSelf(L, 1); return r ? PushVec3(L, r->Transform.Rotation) : 0; }
int E_GetScale(lua_State* L)    { auto* r = RecordFromSelf(L, 1); return r ? PushVec3(L, r->Transform.Scale) : 0; }

int E_SetPosition(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) {
        r->Transform.Position = { (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3), (float)luaL_checknumber(L, 4) };
        if (r->HasRigidBody && g_Engine && g_Engine->GetPhysicsEngine()) {
            if (RigidBody* b = g_Engine->GetPhysicsEngine()->GetBodyByEntityID(r->ID)) {
                b->Position = r->Transform.Position;
            }
        }
    }
    return 0;
}
int E_SetRotation(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1))
        r->Transform.Rotation = { (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3), (float)luaL_checknumber(L, 4) };
    return 0;
}
int E_SetScale(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1))
        r->Transform.Scale = { (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3), (float)luaL_checknumber(L, 4) };
    return 0;
}
int E_Translate(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) {
        r->Transform.Position.x += (float)luaL_checknumber(L, 2);
        r->Transform.Position.y += (float)luaL_checknumber(L, 3);
        r->Transform.Position.z += (float)luaL_checknumber(L, 4);
        if (r->HasRigidBody && g_Engine && g_Engine->GetPhysicsEngine()) {
            if (RigidBody* b = g_Engine->GetPhysicsEngine()->GetBodyByEntityID(r->ID)) {
                b->Position = r->Transform.Position;
            }
        }
    }
    return 0;
}
int E_Rotate(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) {
        r->Transform.Rotation.x += (float)luaL_checknumber(L, 2);
        r->Transform.Rotation.y += (float)luaL_checknumber(L, 3);
        r->Transform.Rotation.z += (float)luaL_checknumber(L, 4);
    }
    return 0;
}
int E_GetName(lua_State* L) {
    auto* r = RecordFromSelf(L, 1);
    if (!r) return 0;
    lua_pushstring(L, r->Tag.Tag.c_str());
    return 1;
}
int E_SetName(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) r->Tag.Tag = luaL_checkstring(L, 2);
    return 0;
}
int E_IsValid(lua_State* L) { lua_pushboolean(L, RecordFromSelf(L, 1) != nullptr); return 1; }
int E_IsActive(lua_State* L) {
    auto* r = RecordFromSelf(L, 1);
    lua_pushboolean(L, r && r->Tag.Active);
    return 1;
}
int E_SetActive(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) r->Tag.Active = lua_toboolean(L, 2) != 0;
    return 0;
}
int E_SetEmissive(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) if (r->HasMesh) r->Mesh.Emissive = (float)luaL_checknumber(L, 2);
    return 0;
}
int E_SetLight(lua_State* L) {   // set_light(r, g, b, intensity [, radius])
    if (auto* r = RecordFromSelf(L, 1)) {
        if (!r->HasPointLight) { r->PointLight = PointLightComponent(); r->HasPointLight = true; }
        r->PointLight.Color = { (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3), (float)luaL_checknumber(L, 4) };
        r->PointLight.Intensity = (float)luaL_checknumber(L, 5);
        if (lua_gettop(L) >= 6) r->PointLight.Radius = (float)luaL_checknumber(L, 6);
    }
    return 0;
}
int E_SetSpotlight(lua_State* L) { // set_spotlight(r, g, b, intensity, radius, innerDeg, outerDeg [, castShadows, dirX, dirY, dirZ])
    if (auto* r = RecordFromSelf(L, 1)) {
        if (!r->HasPointLight) { r->PointLight = PointLightComponent(); r->HasPointLight = true; }
        r->PointLight.IsSpotLight = true;
        r->PointLight.Color = { (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3), (float)luaL_checknumber(L, 4) };
        r->PointLight.Intensity = (float)luaL_checknumber(L, 5);
        r->PointLight.Radius = (float)luaL_optnumber(L, 6, 28.0);
        r->PointLight.InnerConeAngle = (float)luaL_optnumber(L, 7, 14.0);
        r->PointLight.OuterConeAngle = (float)luaL_optnumber(L, 8, 28.0);
        if (lua_gettop(L) >= 9 && !lua_isnil(L, 9)) {
            r->PointLight.CastShadows = (lua_toboolean(L, 9) != 0);
        }
        if (lua_gettop(L) >= 12) {
            Vec3 d = Vec3((float)luaL_checknumber(L, 10), (float)luaL_checknumber(L, 11), (float)luaL_checknumber(L, 12)).Normalized();
            if (d.LengthSquared() > 1e-6f) {
                float pitchDeg = ToDegrees(std::asin(std::clamp(d.y, -0.9999f, 0.9999f)));
                float yawDeg = ToDegrees(std::atan2(-d.x, -d.z));
                r->Transform.Rotation = { pitchDeg, yawDeg, 0.0f };
            }
        }
    }
    return 0;
}
int E_SetPostProcess(lua_State* L) { // set_post_process(exposure, contrast, saturation [, vignette, ca, filmGrain, bloom])
    if (auto* r = RecordFromSelf(L, 1)) {
        if (!r->HasPostProcessVolume) {
            r->PostProcessVolume = PostProcessVolumeComponent();
            r->PostProcessVolume.IsUnbound = true;
            r->HasPostProcessVolume = true;
        }
        r->PostProcessVolume.Enabled = true;
        r->PostProcessVolume.Exposure = (float)luaL_optnumber(L, 2, r->PostProcessVolume.Exposure);
        r->PostProcessVolume.Contrast = (float)luaL_optnumber(L, 3, r->PostProcessVolume.Contrast);
        r->PostProcessVolume.Saturation = (float)luaL_optnumber(L, 4, r->PostProcessVolume.Saturation);
        if (lua_gettop(L) >= 5 && !lua_isnil(L, 5)) {
            float v = (float)luaL_checknumber(L, 5);
            r->PostProcessVolume.EnableVignette = (v > 0.001f);
            r->PostProcessVolume.Vignette = v;
        }
        if (lua_gettop(L) >= 6 && !lua_isnil(L, 6)) {
            float ca = (float)luaL_checknumber(L, 6);
            r->PostProcessVolume.EnableChromaticAberration = (ca > 0.0001f);
            r->PostProcessVolume.ChromaticAberration = ca;
        }
        if (lua_gettop(L) >= 7 && !lua_isnil(L, 7)) {
            float fg = (float)luaL_checknumber(L, 7);
            r->PostProcessVolume.EnableFilmGrain = (fg > 0.0005f);
            r->PostProcessVolume.FilmGrainIntensity = fg;
        }
        if (lua_gettop(L) >= 8 && !lua_isnil(L, 8)) {
            float bl = (float)luaL_checknumber(L, 8);
            r->PostProcessVolume.EnableBloom = (bl > 0.001f);
            r->PostProcessVolume.BloomIntensity = bl;
        }
    }
    return 0;
}
int E_Destroy(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) g_Engine->GetScene()->DestroyEntity(Entity(r->ID, g_Engine->GetScene()));
    return 0;
}
int E_GetHealth(lua_State* L) {
    auto* r = RecordFromSelf(L, 1);
    lua_pushnumber(L, r ? r->Health : 0.0f);
    return 1;
}
int E_SetHealth(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) {
        r->Health = (float)luaL_checknumber(L, 2);
        if (r->HasInteractive) r->Interactive.Health = r->Health;
    }
    return 0;
}
int E_GetMaxHealth(lua_State* L) {
    auto* r = RecordFromSelf(L, 1);
    lua_pushnumber(L, r ? r->MaxHealth : 0.0f);
    return 1;
}
int E_SetMaxHealth(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) {
        r->MaxHealth = (float)luaL_checknumber(L, 2);
        if (r->HasInteractive) r->Interactive.MaxHealth = r->MaxHealth;
    }
    return 0;
}
int E_Damage(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) {
        float amt = (float)luaL_checknumber(L, 2);
        uint32_t id = r->ID;
        if (g_Engine) g_Engine->InvokeDamage(id, amt, g_Engine->GetCamera());
    }
    return 0;
}
int E_SetPrompt(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) {
        if (!r->HasInteractive) { r->Interactive = InteractiveComponent(); r->HasInteractive = true; }
        r->Interactive.PromptText = luaL_checkstring(L, 2);
    }
    return 0;
}
int E_GetPrompt(lua_State* L) {
    auto* r = RecordFromSelf(L, 1);
    lua_pushstring(L, (r && r->HasInteractive) ? r->Interactive.PromptText.c_str() : "");
    return 1;
}
int E_IsLit(lua_State* L) {
    auto* r = RecordFromSelf(L, 1);
    lua_pushboolean(L, r && r->HasInteractive && r->Interactive.IsLit);
    return 1;
}
int E_SetLit(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) {
        if (!r->HasInteractive) { r->Interactive = InteractiveComponent(); r->HasInteractive = true; }
        r->Interactive.IsLit = lua_toboolean(L, 2) != 0;
    }
    return 0;
}
int E_SetParent(lua_State* L) {
    auto* r = RecordFromSelf(L, 1);
    if (!r) return 0;
    if (lua_isnoneornil(L, 2)) {
        r->ParentID = 0;
        return 0;
    }
    uint32_t parentID = 0;
    if (lua_istable(L, 2)) {
        if (auto* p = RecordFromSelf(L, 2)) parentID = p->ID;
    } else if (lua_isinteger(L, 2)) {
        parentID = static_cast<uint32_t>(lua_tointeger(L, 2));
    }
    if (parentID != r->ID) {
        r->ParentID = parentID;
    }
    return 0;
}
int E_GetParent(lua_State* L) {
    auto* r = RecordFromSelf(L, 1);
    if (!r || r->ParentID == 0 || !g_Engine || !g_Engine->GetScene() || !g_Engine->GetScene()->FindRecord(r->ParentID)) {
        lua_pushnil(L);
        return 1;
    }
    PushEntityTable(L, r->ParentID);
    return 1;
}
int E_GetWorldPosition(lua_State* L) {
    auto* r = RecordFromSelf(L, 1);
    if (!r || !g_Engine || !g_Engine->GetScene()) return 0;
    return PushVec3(L, g_Engine->GetScene()->GetWorldPosition(r->ID));
}
int E_SetTexture(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) {
        if (!r->HasMesh) { r->Mesh = MeshComponent(); r->HasMesh = true; }
        r->Mesh.AlbedoTexturePath = luaL_optstring(L, 2, "");
    }
    return 0;
}
int E_GetTexture(lua_State* L) {
    auto* r = RecordFromSelf(L, 1);
    lua_pushstring(L, (r && r->HasMesh) ? r->Mesh.AlbedoTexturePath.c_str() : "");
    return 1;
}
int E_SetModel(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) {
        const std::string path = luaL_checkstring(L, 2);
        if (!r->HasMesh) {
            r->Mesh = MeshComponent(path, PBRMaterialType::PillarMarble);
            r->HasMesh = true;
        } else {
            r->Mesh.Shape = MeshShape::CustomModel;
            r->Mesh.ModelPath = path;
        }
    }
    return 0;
}
int E_GetModel(lua_State* L) {
    auto* r = RecordFromSelf(L, 1);
    lua_pushstring(L, (r && r->HasMesh) ? r->Mesh.ModelPath.c_str() : "");
    return 1;
}
int E_PlayAnimation(lua_State* L) { // self:play_animation(clipNameOrIdx [, loop, speed, forceRestart])
    if (auto* r = RecordFromSelf(L, 1)) {
        if (!r->HasSkeletalMesh) {
            r->SkeletalMesh = SkeletalMeshComponent();
            r->HasSkeletalMesh = true;
        }
        const bool forceRestart = (lua_gettop(L) >= 5 && lua_isboolean(L, 5)) ? (lua_toboolean(L, 5) != 0) : false;
        const int prevClip = r->SkeletalMesh.ActiveClipIndex;
        if (lua_isnumber(L, 2)) {
            int newIdx = static_cast<int>(lua_tointeger(L, 2));
            if (newIdx != prevClip || forceRestart || !r->SkeletalMesh.IsPlaying) {
                r->SkeletalMesh.ActiveClipIndex = newIdx;
                r->SkeletalMesh.CurrentTime = 0.0f;
            }
            r->SkeletalMesh.IsPlaying = true;
        } else if (lua_isstring(L, 2)) {
            std::string clipName = lua_tostring(L, 2);
            auto mdl = ModelManager::GetOrLoadModel(r->SkeletalMesh.ModelPath);
            if (mdl && mdl->HasSkeletalAnimation()) {
                for (size_t i = 0; i < mdl->GetAnimationCount(); ++i) {
                    if (mdl->GetAnimationName(i).find(clipName) != std::string::npos) {
                        int newIdx = static_cast<int>(i);
                        if (newIdx != prevClip || forceRestart || !r->SkeletalMesh.IsPlaying) {
                            r->SkeletalMesh.ActiveClipIndex = newIdx;
                            r->SkeletalMesh.CurrentTime = 0.0f;
                        }
                        r->SkeletalMesh.ActiveClipName = mdl->GetAnimationName(i);
                        r->SkeletalMesh.IsPlaying = true;
                        break;
                    }
                }
            }
        }
        if (lua_gettop(L) >= 3 && lua_isboolean(L, 3)) {
            r->SkeletalMesh.Loop = lua_toboolean(L, 3) != 0;
        }
        if (lua_gettop(L) >= 4 && lua_isnumber(L, 4)) {
            r->SkeletalMesh.PlaybackSpeed = static_cast<float>(lua_tonumber(L, 4));
        }
    }
    return 0;
}
int E_AttachSocket(lua_State* L) { // self:attach_socket(boneName, childEntityOrId [, ox,oy,oz, rx,ry,rz, sx,sy,sz])
    if (auto* r = RecordFromSelf(L, 1)) {
        if (!r->HasSkeletalMesh) {
            r->SkeletalMesh = SkeletalMeshComponent();
            r->HasSkeletalMesh = true;
        }
        const std::string boneName = luaL_checkstring(L, 2);
        uint32_t childId = 0;
        if (lua_istable(L, 3) || lua_isuserdata(L, 3)) {
            if (auto* c = RecordFromSelf(L, 3)) childId = c->ID;
        } else if (lua_isnumber(L, 3)) {
            childId = static_cast<uint32_t>(lua_tointeger(L, 3));
        }
        const bool hasTransformArgs = (lua_gettop(L) >= 6);
        const Vec3 offPos = hasTransformArgs
            ? Vec3{static_cast<float>(luaL_optnumber(L, 4, 0.0)), static_cast<float>(luaL_optnumber(L, 5, 0.0)), static_cast<float>(luaL_optnumber(L, 6, 0.0))}
            : Vec3{0.0f, 0.0f, 0.0f};
        const Vec3 offRot = (lua_gettop(L) >= 9)
            ? Vec3{static_cast<float>(luaL_optnumber(L, 7, 0.0)), static_cast<float>(luaL_optnumber(L, 8, 0.0)), static_cast<float>(luaL_optnumber(L, 9, 0.0))}
            : Vec3{0.0f, 0.0f, 0.0f};
        const Vec3 offScale = (lua_gettop(L) >= 12)
            ? Vec3{static_cast<float>(luaL_optnumber(L, 10, 1.0)), static_cast<float>(luaL_optnumber(L, 11, 1.0)), static_cast<float>(luaL_optnumber(L, 12, 1.0))}
            : Vec3{1.0f, 1.0f, 1.0f};

        if (r->SkeletalMesh.AttachedChildID == 0 || r->SkeletalMesh.AttachedChildID == childId) {
            r->SkeletalMesh.SocketBoneName = boneName;
            r->SkeletalMesh.AttachedChildID = childId;
            if (hasTransformArgs) {
                r->SkeletalMesh.SocketOffsetPos = offPos;
                r->SkeletalMesh.SocketOffsetRot = offRot;
                r->SkeletalMesh.SocketOffsetScale = offScale;
            }
        } else if (childId != 0) {
            bool updated = false;
            for (auto& ex : r->SkeletalMesh.ExtraSockets) {
                if (ex.ChildID == childId) {
                    ex.BoneName = boneName;
                    if (hasTransformArgs) {
                        ex.OffsetPos = offPos;
                        ex.OffsetRot = offRot;
                        ex.OffsetScale = offScale;
                    }
                    updated = true;
                    break;
                }
            }
            if (!updated) {
                BoneSocketAttachment ex;
                ex.BoneName = boneName;
                ex.ChildID = childId;
                ex.OffsetPos = offPos;
                ex.OffsetRot = offRot;
                ex.OffsetScale = offScale;
                r->SkeletalMesh.ExtraSockets.push_back(std::move(ex));
            }
        }
    }
    return 0;
}

int E_PlaySound(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) {
        const char* path = luaL_checkstring(L, 2);
        float vol = (lua_gettop(L) >= 3 && lua_isnumber(L, 3)) ? static_cast<float>(lua_tonumber(L, 3)) : 1.0f;
        if (g_Engine && g_Engine->GetAudioEngine() && path && path[0] != '\0') {
            g_Engine->GetAudioEngine()->PlaySoundFile3D(path, r->Transform.Position, vol);
        }
    }
    return 0;
}

int E_PlayAudio(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) {
        if (r->HasAudioSource) {
            r->AudioSource.RequestPlay = true;
            r->AudioSource.IsPlaying = true;
            if (g_Engine && g_Engine->GetAudioEngine() && !r->AudioSource.ClipPath.empty()) {
                if (r->AudioSource.Spatial3D) {
                    g_Engine->GetAudioEngine()->PlaySoundFile3D(r->AudioSource.ClipPath, r->Transform.Position, r->AudioSource.Volume);
                } else {
                    g_Engine->GetAudioEngine()->PlaySoundFile(r->AudioSource.ClipPath, r->AudioSource.Volume);
                }
            }
        }
    }
    return 0;
}

int E_StopAudio(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) {
        if (r->HasAudioSource) {
            r->AudioSource.RequestStop = true;
            r->AudioSource.IsPlaying = false;
        }
    }
    return 0;
}
int E_SetCollider(lua_State* L) { // self:set_collider(sx, sy, sz [, isTrigger])
    if (auto* r = RecordFromSelf(L, 1)) {
        Vec3 size = {
            (float)luaL_optnumber(L, 2, 1.0),
            (float)luaL_optnumber(L, 3, 1.0),
            (float)luaL_optnumber(L, 4, 1.0)
        };
        bool isTrig = lua_gettop(L) >= 5 ? (lua_toboolean(L, 5) != 0) : false;
        r->Collider = ColliderComponent(ColliderType::Box, size, {0.0f, 0.0f, 0.0f}, !isTrig);
        r->Collider.Enabled = true;
        r->Collider.IsTrigger = isTrig;
        r->HasCollider = true;
    }
    return 0;
}
int E_SetColliderEnabled(lua_State* L) { // self:set_collider_enabled(bool)
    if (auto* r = RecordFromSelf(L, 1)) {
        if (r->HasCollider) {
            r->Collider.Enabled = (lua_toboolean(L, 2) != 0);
        }
    }
    return 0;
}
int E_IsTrigger(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) {
        lua_pushboolean(L, r->HasCollider && r->Collider.Enabled && r->Collider.IsTrigger);
        return 1;
    }
    lua_pushboolean(L, false);
    return 1;
}
int E_SetScript(lua_State* L) { // self:set_script(path)
    auto* r = RecordFromSelf(L, 1);
    if (!r || !g_Engine) return 0;
    const std::string path = luaL_optstring(L, 2, "");
    uint32_t id = r->ID;
    g_Engine->AttachOrReloadScript(id, path);
    return 0;
}
int E_GetScript(lua_State* L) {
    auto* r = RecordFromSelf(L, 1);
    lua_pushstring(L, (r && r->HasScript) ? r->Script.Path.c_str() : "");
    return 1;
}
int E_LookAt(lua_State* L) { // self:look_at(tx, ty, tz [, yawOffset])
    auto* r = RecordFromSelf(L, 1);
    if (!r || !g_Engine || !g_Engine->GetScene()) return 0;
    Vec3 target = { (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3), (float)luaL_checknumber(L, 4) };
    Vec3 pos = g_Engine->GetScene()->GetWorldPosition(r->ID);
    Vec3 diff = target - pos;
    float flatLen = std::sqrt(diff.x * diff.x + diff.z * diff.z);
    if (flatLen > 1e-5f) {
        float yawOffset = (lua_gettop(L) >= 5 && lua_isnumber(L, 5)) ? static_cast<float>(lua_tonumber(L, 5)) : 0.0f;
        r->Transform.Rotation.y = std::atan2(diff.x, diff.z) * (180.0f / 3.1415926535f) + yawOffset;
    }
    return 0;
}
int E_DistanceTo(lua_State* L) { // self:distance_to(tx, ty, tz) -> number
    auto* r = RecordFromSelf(L, 1);
    if (!r || !g_Engine || !g_Engine->GetScene()) {
        lua_pushnumber(L, 0.0);
        return 1;
    }
    Vec3 target = { (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3), (float)luaL_checknumber(L, 4) };
    Vec3 pos = g_Engine->GetScene()->GetWorldPosition(r->ID);
    lua_pushnumber(L, (target - pos).Length());
    return 1;
}
int E_SetMaterial(lua_State* L) { // self:set_material("path/to.hela_mat" | "cobble" | "gold" | "marble" | "wood" | "iron" | "neon")
    auto* r = RecordFromSelf(L, 1);
    if (!r) return 0;
    if (!r->HasMesh) { r->Mesh = MeshComponent(); r->HasMesh = true; }
    std::string mat = luaL_checkstring(L, 2);
    if (mat.find(".hela_mat") != std::string::npos || mat.find('/') != std::string::npos || mat.find('\\') != std::string::npos) {
        r->Mesh.MaterialAssetPath = mat;
    } else {
        std::string lower = mat;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (lower.find("gold") != std::string::npos) r->Mesh.MaterialAssetPath = "assets/materials/cyber_gold.hela_mat";
        else if (lower.find("marble") != std::string::npos) r->Mesh.MaterialAssetPath = "assets/materials/marble.hela_mat";
        else if (lower.find("wood") != std::string::npos) r->Mesh.MaterialAssetPath = "assets/materials/teak_wood.hela_mat";
        else if (lower.find("iron") != std::string::npos) r->Mesh.MaterialAssetPath = "assets/materials/rusted_iron.hela_mat";
        else if (lower.find("neon") != std::string::npos) r->Mesh.MaterialAssetPath = "assets/materials/crystal_neon.hela_mat";
        else r->Mesh.MaterialAssetPath = "assets/materials/cobblestone.hela_mat";
    }
    return 0;
}
int E_GetMaterial(lua_State* L) {
    auto* r = RecordFromSelf(L, 1);
    if (!r || !r->HasMesh) { lua_pushstring(L, "assets/materials/cobblestone.hela_mat"); return 1; }
    lua_pushstring(L, r->Mesh.GetEffectiveMaterialPath().c_str());
    return 1;
}
int E_SetVelocity(lua_State* L) {
    if (auto* r = RecordFromSelf(L, 1)) {
        if (!r->HasRigidBody) { r->RigidBody = RigidBodyComponent(); r->HasRigidBody = true; }
        r->RigidBody.LinearVelocity = {
            (float)luaL_checknumber(L, 2),
            (float)luaL_checknumber(L, 3),
            (float)luaL_checknumber(L, 4)
        };
        if (g_Engine && g_Engine->GetPhysicsEngine()) {
            if (RigidBody* b = g_Engine->GetPhysicsEngine()->GetBodyByEntityID(r->ID)) {
                b->LinearVelocity = r->RigidBody.LinearVelocity;
            }
        }
    }
    return 0;
}
int E_GetVelocity(lua_State* L) {
    auto* r = RecordFromSelf(L, 1);
    if (!r || !r->HasRigidBody) return PushVec3(L, {0.0f, 0.0f, 0.0f});
    return PushVec3(L, r->RigidBody.LinearVelocity);
}
int E_ApplyImpulse(lua_State* L) { // entity:apply_impulse(ix, iy, iz)
    auto* r = RecordFromSelf(L, 1);
    if (!r) return 0;
    if (!r->HasRigidBody) { r->RigidBody = RigidBodyComponent(); r->HasRigidBody = true; }
    const Vec3 imp{ (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3), (float)luaL_checknumber(L, 4) };
    bool applied = false;
    if (g_Engine && g_Engine->GetPhysicsEngine()) {
        applied = g_Engine->GetPhysicsEngine()->ApplyBodyImpulse(r->ID, imp);
        if (auto* b = g_Engine->GetPhysicsEngine()->GetBodyByEntityID(r->ID)) {
            r->RigidBody.LinearVelocity = b->LinearVelocity;
        }
    }
    if (!applied && r->RigidBody.IsDynamic) {
        const float invM = (r->RigidBody.Mass > 0.0001f) ? (1.0f / r->RigidBody.Mass) : 1.0f;
        r->RigidBody.LinearVelocity = r->RigidBody.LinearVelocity + imp * invM;
    }
    return 0;
}
int E_ApplyForce(lua_State* L) { // entity:apply_force(fx, fy, fz)
    auto* r = RecordFromSelf(L, 1);
    if (!r) return 0;
    if (!r->HasRigidBody) { r->RigidBody = RigidBodyComponent(); r->HasRigidBody = true; }
    const Vec3 force{ (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3), (float)luaL_checknumber(L, 4) };
    if (g_Engine && g_Engine->GetPhysicsEngine()) {
        g_Engine->GetPhysicsEngine()->ApplyBodyForce(r->ID, force);
    }
    return 0;
}
int E_SetGravityScale(lua_State* L) { // entity:set_gravity_scale(scale)
    auto* r = RecordFromSelf(L, 1);
    if (!r) return 0;
    if (!r->HasRigidBody) { r->RigidBody = RigidBodyComponent(); r->HasRigidBody = true; }
    const float scale = (float)luaL_checknumber(L, 2);
    r->RigidBody.GravityScale = scale;
    if (g_Engine && g_Engine->GetPhysicsEngine()) {
        g_Engine->GetPhysicsEngine()->SetBodyGravityScale(r->ID, scale);
    }
    return 0;
}
int E_SetVehicleInput(lua_State* L) { // entity:set_vehicle_input(throttle, steering, brake[, handbrake])
    auto* r = RecordFromSelf(L, 1);
    if (!r) return 0;
    if (!r->HasVehicle) { r->Vehicle = VehicleComponent(); r->HasVehicle = true; }
    r->Vehicle.Throttle = static_cast<float>(luaL_checknumber(L, 2));
    r->Vehicle.Steering = static_cast<float>(luaL_checknumber(L, 3));
    r->Vehicle.Brake = static_cast<float>(luaL_optnumber(L, 4, 0.0));
    r->Vehicle.Handbrake = static_cast<float>(luaL_optnumber(L, 5, 0.0));
    if (g_Engine && g_Engine->GetPhysicsEngine()) {
        g_Engine->GetPhysicsEngine()->UpdateVehicleInput(
            r->ID, r->Vehicle.Throttle, r->Vehicle.Steering, r->Vehicle.Brake, r->Vehicle.Handbrake);
    }
    return 0;
}
int E_GetVehicleSpeed(lua_State* L) { // entity:get_vehicle_speed() -> km/h
    auto* r = RecordFromSelf(L, 1);
    lua_pushnumber(L, (r && r->HasVehicle) ? r->Vehicle.SpeedKmh : 0.0);
    return 1;
}
int E_GetTag(lua_State* L) { // entity:get_tag() -> string
    auto* r = RecordFromSelf(L, 1);
    lua_pushstring(L, r ? r->Tag.GetPrimaryTag().c_str() : "");
    return 1;
}
int E_SetTag(lua_State* L) { // entity:set_tag(tag)
    if (auto* r = RecordFromSelf(L, 1)) {
        r->Tag.SetPrimaryTag(luaL_checkstring(L, 2));
    }
    return 0;
}
int E_HasTag(lua_State* L) { // entity:has_tag(tag) -> bool
    auto* r = RecordFromSelf(L, 1);
    lua_pushboolean(L, (r && r->Tag.HasTag(luaL_checkstring(L, 2))) ? 1 : 0);
    return 1;
}
int E_GetChildren(lua_State* L) { // entity:get_children() -> table of child entities
    auto* r = RecordFromSelf(L, 1);
    lua_newtable(L);
    if (!r || !g_Engine || !g_Engine->GetScene()) return 1;
    int idx = 1;
    const uint32_t parentID = r->ID;
    for (const auto& rec : g_Engine->GetScene()->GetEntities()) {
        if (rec.ParentID == parentID) {
            PushEntityTable(L, rec.ID);
            lua_rawseti(L, -2, idx++);
        }
    }
    return 1;
}
int E_MoveTo(lua_State* L) { // entity:move_to(x, y, z [, speed])
    auto* r = RecordFromSelf(L, 1);
    if (!r) return 0;
    r->HasMoveTarget = true;
    r->MoveTarget = { (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3), (float)luaL_checknumber(L, 4) };
    if (lua_gettop(L) >= 5 && !lua_isnil(L, 5)) {
        r->MoveSpeed = std::max(0.05f, (float)luaL_checknumber(L, 5));
    }
    return 0;
}
int E_StopMovement(lua_State* L) { // entity:stop_movement()
    auto* r = RecordFromSelf(L, 1);
    if (!r) return 0;
    r->HasMoveTarget = false;
    if (r->HasRigidBody) {
        r->RigidBody.LinearVelocity = {0.0f, 0.0f, 0.0f};
        if (g_Engine && g_Engine->GetPhysicsEngine()) {
            if (RigidBody* b = g_Engine->GetPhysicsEngine()->GetBodyByEntityID(r->ID)) {
                b->LinearVelocity = {0.0f, 0.0f, 0.0f};
            }
        }
    }
    if (r->HasAIController) {
        r->AIController.State = AIState::Idle;
    }
    return 0;
}

// ---- hela.* globals ---------------------------------------------------------
int H_Log(lua_State* L) {
    std::string msg;
    const int n = lua_gettop(L);
    for (int i = 1; i <= n; ++i) {
        size_t len = 0;
        const char* s = luaL_tolstring(L, i, &len);
        if (i > 1) msg += "\t";
        msg.append(s, len);
        lua_pop(L, 1);
    }
    if (g_Engine) g_Engine->Log(msg);
    return 0;
}
int H_Time(lua_State* L) { lua_pushnumber(L, g_Engine ? g_Engine->GetTime() : 0.0); return 1; }
int H_KeyDown(lua_State* L) {
    const int key = KeyFromName(luaL_checkstring(L, 1));
    const bool down = (key >= 0) && ((g_Engine && g_Engine->QueryKey(key)) || Input::IsKeyPressed(static_cast<KeyCode>(key)));
    lua_pushboolean(L, down);
    return 1;
}
int H_MouseDown(lua_State* L) {
    const int btn = (int)luaL_checkinteger(L, 1);
    const bool down = (g_Engine && g_Engine->QueryMouse(btn)) || Input::IsMouseButtonPressed(static_cast<MouseCode>(btn));
    lua_pushboolean(L, down);
    return 1;
}
int H_Find(lua_State* L) {
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    const std::string name = luaL_checkstring(L, 1);
    for (const auto& rec : g_Engine->GetScene()->GetEntities()) {
        if (rec.Tag.Tag == name) { PushEntityTable(L, rec.ID); return 1; }
    }
    return 0;
}
int H_PlayerPosition(lua_State* L) {
    if (!g_Engine || !g_Engine->GetCamera()) return 0;
    return PushVec3(L, g_Engine->GetCamera()->GetPlayerPosition());
}
int H_SetPlayerPosition(lua_State* L) {
    if (!g_Engine || !g_Engine->GetCamera()) return 0;
    g_Engine->GetCamera()->SetPlayerFeetPosition({
        (float)luaL_checknumber(L, 1),
        (float)luaL_checknumber(L, 2),
        (float)luaL_checknumber(L, 3)
    });
    return 0;
}
int H_PushPlayer(lua_State* L) {
    if (!g_Engine || !g_Engine->GetCamera()) return 0;
    g_Engine->GetCamera()->AddPlayerImpulse({
        (float)luaL_checknumber(L, 1),
        (float)luaL_checknumber(L, 2),
        (float)luaL_checknumber(L, 3)
    });
    return 0;
}
int H_PlayerVelocity(lua_State* L) {
    if (!g_Engine || !g_Engine->GetCamera()) return 0;
    return PushVec3(L, g_Engine->GetCamera()->GetMovementVelocity());
}
int H_PlayerGrounded(lua_State* L) {
    lua_pushboolean(L, g_Engine && g_Engine->GetCamera() && g_Engine->GetCamera()->IsGrounded());
    return 1;
}
int H_CameraForward(lua_State* L) {
    if (!g_Engine || !g_Engine->GetCamera()) return PushVec3(L, {0.0f, 0.0f, -1.0f});
    return PushVec3(L, g_Engine->GetCamera()->GetFront());
}
int H_CameraRight(lua_State* L) {
    if (!g_Engine || !g_Engine->GetCamera()) return PushVec3(L, {1.0f, 0.0f, 0.0f});
    return PushVec3(L, g_Engine->GetCamera()->GetRight());
}
int H_CameraUp(lua_State* L) {
    if (!g_Engine || !g_Engine->GetCamera()) return PushVec3(L, {0.0f, 1.0f, 0.0f});
    return PushVec3(L, g_Engine->GetCamera()->GetUp());
}
int H_CameraPosition(lua_State* L) {
    if (!g_Engine || !g_Engine->GetCamera()) return PushVec3(L, {0.0f, 0.0f, 0.0f});
    return PushVec3(L, g_Engine->GetCamera()->GetPosition());
}
int H_CameraRotation(lua_State* L) {
    if (!g_Engine || !g_Engine->GetCamera()) {
        lua_pushnumber(L, -90.0);
        lua_pushnumber(L, 0.0);
        return 2;
    }
    lua_pushnumber(L, g_Engine->GetCamera()->GetYaw());
    lua_pushnumber(L, g_Engine->GetCamera()->GetPitch());
    return 2;
}
int H_SetCameraRotation(lua_State* L) {
    if (g_Engine && g_Engine->GetCamera()) {
        float yaw = (float)luaL_checknumber(L, 1);
        float pitch = (float)luaL_optnumber(L, 2, g_Engine->GetCamera()->GetPitch());
        g_Engine->GetCamera()->SetRotation(yaw, pitch);
    }
    return 0;
}
int H_CameraLookAt(lua_State* L) {
    if (g_Engine && g_Engine->GetCamera()) {
        float tx = (float)luaL_checknumber(L, 1);
        float ty = (float)luaL_checknumber(L, 2);
        float tz = (float)luaL_checknumber(L, 3);
        Vec3 eye = g_Engine->GetCamera()->GetPosition();
        float dx = tx - eye.x;
        float dy = ty - eye.y;
        float dz = tz - eye.z;
        float hDist = std::sqrt(dx * dx + dz * dz);
        if (hDist > 0.001f || std::abs(dy) > 0.001f) {
            float yawDeg = std::atan2(dz, dx) * (180.0f / 3.14159265f);
            float pitchDeg = std::atan2(dy, std::max(hDist, 0.001f)) * (180.0f / 3.14159265f);
            g_Engine->GetCamera()->SetRotation(yawDeg, std::clamp(pitchDeg, -85.0f, 85.0f));
        }
    }
    return 0;
}
int H_TerrainHeight(lua_State* L) {
    float x = (float)luaL_checknumber(L, 1);
    float z = (float)luaL_checknumber(L, 2);
    float curY = (float)luaL_optnumber(L, 3, 20.0);
    float h = 0.0f;
    if (g_Engine && g_Engine->GetPhysicsEngine() && g_Engine->GetPhysicsEngine()->GetActiveTerrain()) {
        h = g_Engine->GetPhysicsEngine()->GetActiveTerrain()->GetHeightAt(x, z);
    } else if (g_Engine && g_Engine->GetCamera()) {
        h = g_Engine->GetCamera()->GetGroundElevation(x, z, curY);
    }
    lua_pushnumber(L, h);
    return 1;
}
int H_CameraShake(lua_State* L) {
    if (g_Engine && g_Engine->GetCamera()) {
        g_Engine->GetCamera()->AddScreenShake((float)luaL_optnumber(L, 1, 0.35));
    }
    return 0;
}
int H_SetThirdPerson(lua_State* L) {
    if (g_Engine && g_Engine->GetCamera()) {
        g_Engine->GetCamera()->SetThirdPerson(lua_toboolean(L, 1) != 0);
    }
    return 0;
}
int H_IsThirdPerson(lua_State* L) {
    lua_pushboolean(L, g_Engine && g_Engine->GetCamera() && g_Engine->GetCamera()->IsThirdPerson());
    return 1;
}
int H_LoadScene(lua_State* L) {
    if (g_Engine && g_Engine->GetScene()) {
        ScriptEngine::SaveGameState(ScriptEngine::GetSaveSlot());
        g_Engine->GetScene()->RequestLoadScene(luaL_checkstring(L, 1));
    }
    return 0;
}
int H_CurrentScene(lua_State* L) {
    if (!g_Engine || !g_Engine->GetScene()) {
        lua_pushstring(L, "");
        return 1;
    }
    lua_pushstring(L, g_Engine->GetScene()->GetCurrentScenePath().c_str());
    return 1;
}
int H_Notify(lua_State* L) {
    if (g_Engine && g_Engine->GetScene())
        g_Engine->GetScene()->SetNotification(luaL_checkstring(L, 1), (float)luaL_optnumber(L, 2, 4.0));
    return 0;
}
int H_SetObjective(lua_State* L) {
    if (g_Engine && g_Engine->GetScene()) g_Engine->GetScene()->SetObjective(luaL_checkstring(L, 1));
    return 0;
}
int H_Spawn(lua_State* L) {   // spawn(name, shapeOrModelPath, x, y, z)  shape: "cube" | "sphere" | "cylinder" | "assets/models/..."
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    const std::string name = luaL_checkstring(L, 1);
    const std::string shape = luaL_optstring(L, 2, "cube");
    Entity e = g_Engine->GetScene()->CreateEntity(name);
    if (shape == "sphere") {
        e.AddMesh(MeshComponent(MeshShape::Sphere, PBRMaterialType::PillarMarble, false, 1.0f));
    } else if (shape == "cylinder") {
        e.AddMesh(MeshComponent(MeshShape::Cylinder, PBRMaterialType::PillarMarble, false, 1.0f));
    } else if (shape == "cube" || shape.empty()) {
        e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, false, 1.0f));
    } else {
        e.AddMesh(MeshComponent(shape, PBRMaterialType::PillarMarble));
    }
    e.GetTransform().Position = { (float)luaL_optnumber(L, 3, 0), (float)luaL_optnumber(L, 4, 0), (float)luaL_optnumber(L, 5, 0) };
    PushEntityTable(L, e.GetID());
    return 1;
}
int H_Clone(lua_State* L) { // hela.clone(sourceEntity [, x, y, z]) -> clonedEntity|nil
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    auto* src = RecordFromSelf(L, 1);
    if (!src) {
        lua_pushnil(L);
        return 1;
    }
    uint32_t srcID = src->ID;
    Entity cloned = g_Engine->GetScene()->CloneEntity(srcID);
    if (!cloned.IsValid()) {
        lua_pushnil(L);
        return 1;
    }
    if (lua_gettop(L) >= 4) {
        cloned.GetTransform().Position = {
            (float)luaL_checknumber(L, 2),
            (float)luaL_checknumber(L, 3),
            (float)luaL_checknumber(L, 4)
        };
    }
    if (auto* cRec = g_Engine->GetScene()->FindRecord(cloned.GetID())) {
        if (cRec->HasScript && cRec->Script.Enabled && !cRec->Script.Path.empty()) {
            std::string scriptPath = cRec->Script.Path;
            g_Engine->AttachOrReloadScript(cloned.GetID(), scriptPath);
        }
    }
    PushEntityTable(L, cloned.GetID());
    return 1;
}

int H_InstantiatePrefab(lua_State* L) { // hela.instantiate_prefab(path [, x, y, z, rx, ry, rz]) -> entity|nil
    if (!g_Engine || !g_Engine->GetScene()) {
        lua_pushnil(L);
        return 1;
    }
    const std::string path = luaL_checkstring(L, 1);
    Vec3 pos = {0.0f, 0.0f, 0.0f};
    if (lua_gettop(L) >= 4) {
        pos.x = static_cast<float>(luaL_optnumber(L, 2, 0.0));
        pos.y = static_cast<float>(luaL_optnumber(L, 3, 0.0));
        pos.z = static_cast<float>(luaL_optnumber(L, 4, 0.0));
    }
    Vec3 rot = {0.0f, 0.0f, 0.0f};
    if (lua_gettop(L) >= 7) {
        rot.x = static_cast<float>(luaL_optnumber(L, 5, 0.0));
        rot.y = static_cast<float>(luaL_optnumber(L, 6, 0.0));
        rot.z = static_cast<float>(luaL_optnumber(L, 7, 0.0));
    }
    Entity e = SceneSerializer::InstantiatePrefab(path, *g_Engine->GetScene(), pos, rot);
    if (!e.IsValid()) {
        lua_pushnil(L);
        return 1;
    }
    if (auto* rec = g_Engine->GetScene()->FindRecord(e.GetID())) {
        if (rec->HasScript && rec->Script.Enabled && !rec->Script.Path.empty()) {
            g_Engine->AttachOrReloadScript(e.GetID(), rec->Script.Path);
        }
    }
    PushEntityTable(L, e.GetID());
    return 1;
}

int H_SavePrefab(lua_State* L) { // hela.save_prefab(path, entity) -> bool
    if (!g_Engine || !g_Engine->GetScene()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const std::string path = luaL_checkstring(L, 1);
    auto* rec = RecordFromSelf(L, 2);
    if (!rec) {
        lua_pushboolean(L, 0);
        return 1;
    }
    Entity e(rec->ID, g_Engine->GetScene());
    bool ok = SceneSerializer::SavePrefab(path, e, *g_Engine->GetScene());
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}
int H_SetWeaponsEnabled(lua_State* L) {
    if (g_Engine && g_Engine->GetScene()) {
        g_Engine->GetScene()->SetWeaponsEnabled(lua_toboolean(L, 1) != 0);
    }
    return 0;
}
int H_WeaponsEnabled(lua_State* L) {
    lua_pushboolean(L, g_Engine && g_Engine->GetScene() && g_Engine->GetScene()->AreWeaponsEnabled());
    return 1;
}

int H_SetPlayerProfile(lua_State* L) { // hela.set_player_profile(path) -> bool
    const std::string path = luaL_checkstring(L, 1);
    bool ok = false;
    if (g_Engine && g_Engine->GetCharacter()) {
        ok = g_Engine->GetCharacter()->LoadProfile(path);
    }
    if (g_Engine && g_Engine->GetScene()) {
        g_Engine->GetScene()->GetSettings().CharacterProfilePath = path;
    }
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int H_GetPlayerProfile(lua_State* L) { // hela.get_player_profile() -> string
    std::string path = "assets/characters/default_mannequin.hela_char";
    if (g_Engine && g_Engine->GetScene()) {
        path = g_Engine->GetScene()->GetSettings().CharacterProfilePath;
    }
    lua_pushstring(L, path.c_str());
    return 1;
}

int H_SetPlayerModel(lua_State* L) { // hela.set_player_model(path) -> bool
    const std::string path = luaL_checkstring(L, 1);
    bool ok = false;
    if (g_Engine && g_Engine->GetCharacter()) {
        ok = g_Engine->GetCharacter()->SetPlayerModel(path);
    }
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int H_EquipWeapon(lua_State* L) { // hela.equip_weapon(index)
    int idx = static_cast<int>(luaL_checkinteger(L, 1));
    if (g_Engine && g_Engine->GetCharacter()) {
        g_Engine->GetCharacter()->SetEquippedWeaponIndex(idx);
    }
    return 0;
}

int H_GetEquippedWeapon(lua_State* L) { // hela.get_equipped_weapon() -> number
    int idx = -1;
    if (g_Engine && g_Engine->GetCharacter()) {
        idx = g_Engine->GetCharacter()->GetEquippedWeaponIndex();
    }
    lua_pushinteger(L, idx);
    return 1;
}

int H_SetPlayerSpeed(lua_State* L) { // hela.set_player_speed(walk, sprint)
    float walk = static_cast<float>(luaL_checknumber(L, 1));
    float sprint = static_cast<float>(luaL_checknumber(L, 2));
    if (g_Engine && g_Engine->GetCharacter()) {
        auto& prof = g_Engine->GetCharacter()->GetProfile();
        prof.WalkSpeed = walk;
        prof.SprintSpeed = sprint;
    }
    return 0;
}
int H_Raycast(lua_State* L) { // hela.raycast(ox, oy, oz, dx, dy, dz [, maxDist]) -> entity|nil, hitX, hitY, hitZ, dist
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    Vec3 origin = { (float)luaL_checknumber(L, 1), (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3) };
    Vec3 dir    = { (float)luaL_checknumber(L, 4), (float)luaL_checknumber(L, 5), (float)luaL_checknumber(L, 6) };
    float maxDist = (float)luaL_optnumber(L, 7, 100.0);
    if (dir.LengthSquared() < 1e-8f) return 0;
    dir = dir.Normalized();

    float bestDist = maxDist;
    uint32_t hitEntityID = 0;
    Vec3 bestHitPoint = origin + dir * maxDist;
    bool hitAny = false;

    auto rayBox = [&](const Vec3& bMin, const Vec3& bMax, float maxT, float& outT) -> bool {
        float tmin = 0.05f;
        float tmax = maxT;
        for (int a = 0; a < 3; ++a) {
            float o = (&origin.x)[a];
            float d = (&dir.x)[a];
            float mn = (&bMin.x)[a];
            float mx = (&bMax.x)[a];
            if (std::abs(d) < 1e-6f) {
                if (o < mn || o > mx) return false;
            } else {
                float invD = 1.0f / d;
                float t0 = (mn - o) * invD;
                float t1 = (mx - o) * invD;
                if (invD < 0.0f) std::swap(t0, t1);
                tmin = std::max(tmin, t0);
                tmax = std::min(tmax, t1);
                if (tmax < tmin) return false;
            }
        }
        if (tmin > 0.05f && tmin < maxT) { outT = tmin; return true; }
        return false;
    };

    // 1. Exact Jolt Physics raycast first (accurate walls, floors, ceilings, closed blast doors)
    if (auto* phys = g_Engine->GetPhysicsEngine()) {
        PhysicsRaycastHit pHit;
        Ray r(origin, dir);
        if (phys->Raycast(r, bestDist, pHit) && pHit.Hit && pHit.Distance < bestDist) {
            bestDist = pHit.Distance;
            bestHitPoint = pHit.Point;
            if (pHit.EntityID != 0) {
                hitEntityID = pHit.EntityID;
            } else if (pHit.Body && pHit.Body->EntityID != 0) {
                hitEntityID = pHit.Body->EntityID;
            }
            hitAny = true;
        }
    }

    // 2. Accurate AABB raycast for scene entities (skeletal enemies, destructibles, non-physics walls/props)
    for (const auto& ent : g_Engine->GetScene()->GetEntities()) {
        if (!ent.Tag.Active) continue;
        if (IsPlayerEntity(ent)) continue;
        if (Renderer3D::IsViewmodelEntity(ent)) continue;
        if (!ent.HasMesh && !ent.HasSkeletalMesh) continue;

        Vec3 entWorldPos = (ent.ParentID != 0) ? g_Engine->GetScene()->GetWorldPosition(ent.ID) : ent.Transform.Position;
        Vec3 bMin, bMax;
        if (ent.HasSkeletalMesh) {
            // Upright creature capsule bounds (feet at entWorldPos.y, head at ~2.15 * scale.y)
            const float rx = std::max(0.42f, 0.48f * std::abs(ent.Transform.Scale.x));
            const float rz = std::max(0.42f, 0.48f * std::abs(ent.Transform.Scale.z));
            const float hy = std::max(1.85f, 1.95f * std::abs(ent.Transform.Scale.y));
            bMin = { entWorldPos.x - rx, entWorldPos.y,      entWorldPos.z - rz };
            bMax = { entWorldPos.x + rx, entWorldPos.y + hy, entWorldPos.z + rz };
        } else if (ent.HasCollider && ent.Collider.Enabled && !ent.Collider.IsTrigger) {
            TransformComponent worldTf = ent.Transform;
            worldTf.Position = entWorldPos;
            AABB box = ent.Collider.GetWorldAABB(worldTf);
            bMin = box.min;
            bMax = box.max;
        } else if (ent.Tag.HasTag("enemy") || ent.Tag.HasTag("egg") || ent.Tag.HasTag("destructible") ||
                   ent.Tag.Tag.rfind("XenoEgg_", 0) == 0 || ent.Tag.Tag.rfind("XenoDrone_", 0) == 0) {
            Vec3 half = {
                std::max(0.28f, std::abs(ent.Transform.Scale.x) * 0.50f),
                std::max(0.35f, std::abs(ent.Transform.Scale.y) * 0.55f),
                std::max(0.28f, std::abs(ent.Transform.Scale.z) * 0.50f)
            };
            bMin = { entWorldPos.x - half.x, entWorldPos.y, entWorldPos.z - half.z };
            bMax = { entWorldPos.x + half.x, entWorldPos.y + half.y * 2.0f, entWorldPos.z + half.z };
        } else if (ent.HasMesh) {
            Vec3 half = {
                std::max(0.25f, std::abs(ent.Transform.Scale.x) * 0.50f),
                std::max(0.25f, std::abs(ent.Transform.Scale.y) * 0.50f),
                std::max(0.25f, std::abs(ent.Transform.Scale.z) * 0.50f)
            };
            bMin = { entWorldPos.x - half.x, entWorldPos.y - half.y, entWorldPos.z - half.z };
            bMax = { entWorldPos.x + half.x, entWorldPos.y + half.y, entWorldPos.z + half.z };
        } else {
            continue;
        }

        float tHit = 0.0f;
        if (rayBox(bMin, bMax, bestDist, tHit)) {
            bestDist = tHit;
            bestHitPoint = origin + dir * tHit;
            hitEntityID = ent.ID;
            hitAny = true;
        }
    }

    if (!hitAny) {
        lua_pushnil(L);
        return 1;
    }
    if (hitEntityID != 0) PushEntityTable(L, hitEntityID);
    else lua_pushnil(L);
    lua_pushnumber(L, bestHitPoint.x);
    lua_pushnumber(L, bestHitPoint.y);
    lua_pushnumber(L, bestHitPoint.z);
    lua_pushnumber(L, bestDist);
    return 5;
}

// ---- In-Game UI / HUD bindings ----------------------------------------------
// Coordinates: values in [0, 1] are treated as normalized viewport fractions, > 1 as pixels.
int H_UIText(lua_State* L) {   // hela.ui_text(x, y, text [, r, g, b, a, scale, centered])
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    GameUICommand cmd;
    cmd.Type = GameUICommandType::Text;
    cmd.X = (float)luaL_checknumber(L, 1);
    cmd.Y = (float)luaL_checknumber(L, 2);
    cmd.Text = luaL_checkstring(L, 3);
    cmd.Color = {
        (float)luaL_optnumber(L, 4, 0.94),
        (float)luaL_optnumber(L, 5, 0.96),
        (float)luaL_optnumber(L, 6, 1.00),
        (float)luaL_optnumber(L, 7, 1.00)
    };
    cmd.Scale = (float)luaL_optnumber(L, 8, 1.0);
    cmd.Centered = (lua_gettop(L) >= 9 && lua_toboolean(L, 9) != 0);
    g_Engine->GetScene()->AddUICommand(cmd);
    return 0;
}
int H_UIBar(lua_State* L) {    // hela.ui_bar(x, y, w, h, fraction [, label [, r, g, b]])
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    GameUICommand cmd;
    cmd.Type = GameUICommandType::Bar;
    cmd.X = (float)luaL_checknumber(L, 1);
    cmd.Y = (float)luaL_checknumber(L, 2);
    cmd.W = (float)luaL_checknumber(L, 3);
    cmd.H = (float)luaL_checknumber(L, 4);
    cmd.Value = std::clamp((float)luaL_checknumber(L, 5), 0.0f, 1.0f);
    cmd.Text = luaL_optstring(L, 6, "");
    cmd.Color = {
        (float)luaL_optnumber(L, 7, 0.18),
        (float)luaL_optnumber(L, 8, 0.78),
        (float)luaL_optnumber(L, 9, 0.42),
        1.0f
    };
    g_Engine->GetScene()->AddUICommand(cmd);
    return 0;
}
int H_UIPanel(lua_State* L) {  // hela.ui_panel(x, y, w, h [, title [, r, g, b, a]])
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    GameUICommand cmd;
    cmd.Type = GameUICommandType::Panel;
    cmd.X = (float)luaL_checknumber(L, 1);
    cmd.Y = (float)luaL_checknumber(L, 2);
    cmd.W = (float)luaL_checknumber(L, 3);
    cmd.H = (float)luaL_checknumber(L, 4);
    cmd.Text = luaL_optstring(L, 5, "");
    cmd.Color = {
        (float)luaL_optnumber(L, 6, 0.06),
        (float)luaL_optnumber(L, 7, 0.08),
        (float)luaL_optnumber(L, 8, 0.12),
        (float)luaL_optnumber(L, 9, 0.86)
    };
    g_Engine->GetScene()->AddUICommand(cmd);
    return 0;
}
int H_UIBanner(lua_State* L) { // hela.ui_banner(title [, subtitle [, r, g, b]])
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    GameUICommand cmd;
    cmd.Type = GameUICommandType::Banner;
    cmd.Text = luaL_checkstring(L, 1);
    cmd.SubText = luaL_optstring(L, 2, "");
    cmd.Color = {
        (float)luaL_optnumber(L, 3, 0.22),
        (float)luaL_optnumber(L, 4, 0.82),
        (float)luaL_optnumber(L, 5, 1.00),
        1.0f
    };
    g_Engine->GetScene()->AddUICommand(cmd);
    return 0;
}
int H_UIButton(lua_State* L) { // hela.ui_button(x, y, w, h, label [, r, g, b, a, scale]) -> bool (clicked)
    if (!g_Engine || !g_Engine->GetScene()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    GameUICommand cmd;
    cmd.Type = GameUICommandType::Button;
    cmd.X = (float)luaL_checknumber(L, 1);
    cmd.Y = (float)luaL_checknumber(L, 2);
    cmd.W = (float)luaL_checknumber(L, 3);
    cmd.H = (float)luaL_checknumber(L, 4);
    cmd.Text = luaL_checkstring(L, 5);
    cmd.Color = {
        (float)luaL_optnumber(L, 6, 0.14),
        (float)luaL_optnumber(L, 7, 0.42),
        (float)luaL_optnumber(L, 8, 0.82),
        (float)luaL_optnumber(L, 9, 0.92)
    };
    cmd.Scale = (float)luaL_optnumber(L, 10, 1.0);
    g_Engine->GetScene()->AddUICommand(cmd);
    bool clicked = g_Engine->GetScene()->ConsumeUIButtonClicked(cmd.Text);
    lua_pushboolean(L, clicked ? 1 : 0);
    return 1;
}
int H_UIImage(lua_State* L) { // hela.ui_image(x, y, w, h, path [, r, g, b, a])
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    GameUICommand cmd;
    cmd.Type = GameUICommandType::Image;
    cmd.X = (float)luaL_checknumber(L, 1);
    cmd.Y = (float)luaL_checknumber(L, 2);
    cmd.W = (float)luaL_checknumber(L, 3);
    cmd.H = (float)luaL_checknumber(L, 4);
    cmd.TexturePath = luaL_checkstring(L, 5);
    cmd.SubText = cmd.TexturePath;
    cmd.Color = {
        (float)luaL_optnumber(L, 6, 1.0),
        (float)luaL_optnumber(L, 7, 1.0),
        (float)luaL_optnumber(L, 8, 1.0),
        (float)luaL_optnumber(L, 9, 1.0)
    };
    g_Engine->GetScene()->AddUICommand(cmd);
    return 0;
}
int H_UIRect(lua_State* L) { // hela.ui_rect(x, y, w, h, r, g, b, a [, br, bg, bb, ba, rounding])
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    GameUICommand cmd;
    cmd.Type = GameUICommandType::Rect;
    cmd.X = (float)luaL_checknumber(L, 1);
    cmd.Y = (float)luaL_checknumber(L, 2);
    cmd.W = (float)luaL_checknumber(L, 3);
    cmd.H = (float)luaL_checknumber(L, 4);
    cmd.Color = {
        (float)luaL_optnumber(L, 5, 0.0),
        (float)luaL_optnumber(L, 6, 0.0),
        (float)luaL_optnumber(L, 7, 0.0),
        (float)luaL_optnumber(L, 8, 1.0)
    };
    cmd.BorderColor = {
        (float)luaL_optnumber(L, 9, 0.0),
        (float)luaL_optnumber(L, 10, 0.0),
        (float)luaL_optnumber(L, 11, 0.0),
        (float)luaL_optnumber(L, 12, 0.0)
    };
    cmd.Rounding = (float)luaL_optnumber(L, 13, 0.0);
    g_Engine->GetScene()->AddUICommand(cmd);
    return 0;
}
int H_UIVignette(lua_State* L) { // hela.ui_vignette(r, g, b, intensity [, alpha])
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    GameUICommand cmd;
    cmd.Type = GameUICommandType::Vignette;
    cmd.Color = {
        (float)luaL_optnumber(L, 1, 0.0),
        (float)luaL_optnumber(L, 2, 0.0),
        (float)luaL_optnumber(L, 3, 0.0),
        (float)luaL_optnumber(L, 5, 0.88)
    };
    cmd.Value = std::clamp((float)luaL_checknumber(L, 4), 0.0f, 1.0f);
    g_Engine->GetScene()->AddUICommand(cmd);
    return 0;
}
int H_UILine(lua_State* L) { // hela.ui_line(x1, y1, x2, y2, r, g, b, a [, thickness])
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    GameUICommand cmd;
    cmd.Type = GameUICommandType::Line;
    cmd.X = (float)luaL_checknumber(L, 1);
    cmd.Y = (float)luaL_checknumber(L, 2);
    cmd.W = (float)luaL_checknumber(L, 3);
    cmd.H = (float)luaL_checknumber(L, 4);
    cmd.Color = {
        (float)luaL_optnumber(L, 5, 1.0),
        (float)luaL_optnumber(L, 6, 1.0),
        (float)luaL_optnumber(L, 7, 1.0),
        (float)luaL_optnumber(L, 8, 1.0)
    };
    cmd.Thickness = (float)luaL_optnumber(L, 9, 1.0);
    g_Engine->GetScene()->AddUICommand(cmd);
    return 0;
}
int H_UICircle(lua_State* L) { // hela.ui_circle(cx, cy, radY, r, g, b, a [, filled, thickness, segs])
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    GameUICommand cmd;
    cmd.Type = GameUICommandType::Circle;
    cmd.X = (float)luaL_checknumber(L, 1);
    cmd.Y = (float)luaL_checknumber(L, 2);
    cmd.W = (float)luaL_checknumber(L, 3);
    cmd.Color = {
        (float)luaL_optnumber(L, 4, 1.0),
        (float)luaL_optnumber(L, 5, 1.0),
        (float)luaL_optnumber(L, 6, 1.0),
        (float)luaL_optnumber(L, 7, 1.0)
    };
    cmd.Rounding = (lua_gettop(L) >= 8 && lua_toboolean(L, 8) != 0) ? 1.0f : 0.0f;
    cmd.Thickness = (float)luaL_optnumber(L, 9, 1.5);
    cmd.Value = (float)luaL_optnumber(L, 10, 32.0);
    g_Engine->GetScene()->AddUICommand(cmd);
    return 0;
}
int H_UIArc(lua_State* L) { // hela.ui_arc(cx, cy, radY, startRad, endRad, r, g, b, a [, thickness, segs])
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    GameUICommand cmd;
    cmd.Type = GameUICommandType::Arc;
    cmd.X = (float)luaL_checknumber(L, 1);
    cmd.Y = (float)luaL_checknumber(L, 2);
    cmd.W = (float)luaL_checknumber(L, 3);
    cmd.H = (float)luaL_checknumber(L, 4);
    cmd.Value = (float)luaL_checknumber(L, 5);
    cmd.Color = {
        (float)luaL_optnumber(L, 6, 1.0),
        (float)luaL_optnumber(L, 7, 1.0),
        (float)luaL_optnumber(L, 8, 1.0),
        (float)luaL_optnumber(L, 9, 1.0)
    };
    cmd.Thickness = (float)luaL_optnumber(L, 10, 2.0);
    cmd.Rounding = (float)luaL_optnumber(L, 11, 24.0);
    g_Engine->GetScene()->AddUICommand(cmd);
    return 0;
}
int H_UIGradRect(lua_State* L) { // hela.ui_grad_rect(x, y, w, h, r1,g1,b1,a1, r2,g2,b2,a2 [, vertical])
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    GameUICommand cmd;
    cmd.Type = GameUICommandType::GradientRect;
    cmd.X = (float)luaL_checknumber(L, 1);
    cmd.Y = (float)luaL_checknumber(L, 2);
    cmd.W = (float)luaL_checknumber(L, 3);
    cmd.H = (float)luaL_checknumber(L, 4);
    cmd.Color = {
        (float)luaL_optnumber(L, 5, 0.0), (float)luaL_optnumber(L, 6, 0.0),
        (float)luaL_optnumber(L, 7, 0.0), (float)luaL_optnumber(L, 8, 1.0)
    };
    cmd.BorderColor = {
        (float)luaL_optnumber(L, 9, 0.0),  (float)luaL_optnumber(L, 10, 0.0),
        (float)luaL_optnumber(L, 11, 0.0), (float)luaL_optnumber(L, 12, 0.0)
    };
    cmd.Centered = (lua_gettop(L) >= 13 && lua_toboolean(L, 13) != 0);
    g_Engine->GetScene()->AddUICommand(cmd);
    return 0;
}
int H_UISlider(lua_State* L) { // hela.ui_slider(x, y, w, h, id, val, minVal, maxVal [, r, g, b]) -> newVal, changed
    float val = (float)luaL_checknumber(L, 6);
    float minV = (float)luaL_checknumber(L, 7);
    float maxV = (float)luaL_checknumber(L, 8);
    if (!g_Engine || !g_Engine->GetScene() || maxV <= minV) {
        lua_pushnumber(L, val);
        lua_pushboolean(L, 0);
        return 2;
    }
    const std::string id = luaL_checkstring(L, 5);
    float norm = std::clamp((val - minV) / (maxV - minV), 0.0f, 1.0f);
    float updatedNorm = norm;
    bool changed = g_Engine->GetScene()->ConsumeUISliderChanged(id, updatedNorm);
    if (changed) {
        norm = std::clamp(updatedNorm, 0.0f, 1.0f);
        val = minV + norm * (maxV - minV);
    }
    GameUICommand cmd;
    cmd.Type = GameUICommandType::Slider;
    cmd.X = (float)luaL_checknumber(L, 1);
    cmd.Y = (float)luaL_checknumber(L, 2);
    cmd.W = (float)luaL_checknumber(L, 3);
    cmd.H = (float)luaL_checknumber(L, 4);
    cmd.SubText = id;
    cmd.Value = norm;
    cmd.Color = {
        (float)luaL_optnumber(L, 9, 0.24),
        (float)luaL_optnumber(L, 10, 0.90),
        (float)luaL_optnumber(L, 11, 0.60),
        1.0f
    };
    g_Engine->GetScene()->AddUICommand(cmd);
    lua_pushnumber(L, val);
    lua_pushboolean(L, changed ? 1 : 0);
    return 2;
}
int H_UIButtonEx(lua_State* L) { // hela.ui_button_ex(x, y, w, h, id, label [, r, g, b, a, scale, selected]) -> clicked, hovered
    if (!g_Engine || !g_Engine->GetScene()) {
        lua_pushboolean(L, 0);
        lua_pushboolean(L, 0);
        return 2;
    }
    GameUICommand cmd;
    cmd.Type = GameUICommandType::ButtonEx;
    cmd.X = (float)luaL_checknumber(L, 1);
    cmd.Y = (float)luaL_checknumber(L, 2);
    cmd.W = (float)luaL_checknumber(L, 3);
    cmd.H = (float)luaL_checknumber(L, 4);
    cmd.SubText = luaL_checkstring(L, 5);
    cmd.Text = luaL_checkstring(L, 6);
    cmd.Color = {
        (float)luaL_optnumber(L, 7, 0.22),
        (float)luaL_optnumber(L, 8, 0.85),
        (float)luaL_optnumber(L, 9, 0.56),
        (float)luaL_optnumber(L, 10, 0.95)
    };
    cmd.Scale = (float)luaL_optnumber(L, 11, 1.0);
    cmd.Centered = (lua_gettop(L) >= 12 && lua_toboolean(L, 12) != 0);
    g_Engine->GetScene()->AddUICommand(cmd);
    bool clicked = g_Engine->GetScene()->ConsumeUIButtonClicked(cmd.SubText) ||
                   g_Engine->GetScene()->ConsumeUIButtonClicked(cmd.Text);
    bool hovered = g_Engine->GetScene()->IsUIHovered(cmd.SubText);
    lua_pushboolean(L, clicked ? 1 : 0);
    lua_pushboolean(L, hovered ? 1 : 0);
    return 2;
}
int H_MousePosNorm(lua_State* L) { // hela.mouse_pos_norm() -> nx, ny
    Vec2 p = (g_Engine && g_Engine->GetScene()) ? g_Engine->GetScene()->GetViewportMouseNorm() : Vec2{0.5f, 0.5f};
    lua_pushnumber(L, p.x);
    lua_pushnumber(L, p.y);
    return 2;
}
int H_SetHUDTheme(lua_State* L) { // hela.set_hud_theme(theme)
    if (g_Engine && g_Engine->GetScene()) {
        g_Engine->GetScene()->SetHUDTheme(luaL_optstring(L, 1, ""));
    }
    return 0;
}
int H_SetHUDVisibility(lua_State* L) { // hela.set_hud_visibility(showCrosshair, showInteract)
    if (g_Engine && g_Engine->GetScene()) {
        bool cross = lua_toboolean(L, 1) != 0;
        bool inter = (lua_gettop(L) >= 2) ? (lua_toboolean(L, 2) != 0) : cross;
        g_Engine->GetScene()->SetHUDVisibility(cross, inter);
    }
    return 0;
}
int H_SetCaptureTab(lua_State* L) { // hela.set_capture_tab(bool)
    if (g_Engine && g_Engine->GetScene()) {
        g_Engine->GetScene()->SetCaptureTabInPlay(lua_toboolean(L, 1) != 0);
    }
    return 0;
}
int H_SetCaptureEsc(lua_State* L) { // hela.set_capture_esc(bool)
    if (g_Engine && g_Engine->GetScene()) {
        g_Engine->GetScene()->SetCaptureEscInPlay(lua_toboolean(L, 1) != 0);
    }
    return 0;
}
int H_Quit(lua_State* L) { // hela.quit()
    (void)L;
    if (g_Engine && g_Engine->GetScene()) {
        g_Engine->GetScene()->RequestStopPlay();
    }
    return 0;
}
int H_SetInputFrozen(lua_State* L) { // hela.set_input_frozen(bool)
    if (g_Engine && g_Engine->GetCamera()) {
        g_Engine->GetCamera()->SetInputFrozen(lua_toboolean(L, 1) != 0);
    }
    return 0;
}
int H_SetCutsceneCamera(lua_State* L) { // hela.set_cutscene_camera(active [, x, y, z, yaw, pitch, fov])
    if (g_Engine && g_Engine->GetCamera()) {
        bool active = lua_toboolean(L, 1) != 0;
        if (active) {
            Vec3 pos{
                (float)luaL_optnumber(L, 2, g_Engine->GetCamera()->GetPosition().x),
                (float)luaL_optnumber(L, 3, g_Engine->GetCamera()->GetPosition().y),
                (float)luaL_optnumber(L, 4, g_Engine->GetCamera()->GetPosition().z)
            };
            float yaw   = (float)luaL_optnumber(L, 5, g_Engine->GetCamera()->GetYaw());
            float pitch = (float)luaL_optnumber(L, 6, g_Engine->GetCamera()->GetPitch());
            float fov   = (float)luaL_optnumber(L, 7, 50.0);
            g_Engine->GetCamera()->SetCutsceneCamera(true, pos, yaw, pitch, fov);
        } else {
            g_Engine->GetCamera()->SetCutsceneCamera(false);
        }
    }
    return 0;
}
int H_SetCrouch(lua_State* L) { // hela.set_crouch(bool)
    if (g_Engine && g_Engine->GetCamera()) {
        g_Engine->GetCamera()->SetCrouching(lua_toboolean(L, 1) != 0);
    }
    return 0;
}
int H_IsCrouching(lua_State* L) { // hela.is_crouching() -> bool
    bool c = (g_Engine && g_Engine->GetCamera() && g_Engine->GetCamera()->IsCrouching());
    lua_pushboolean(L, c ? 1 : 0);
    return 1;
}
int H_RequestStopPlay(lua_State* L) { // hela.request_stop_play()
    if (g_Engine && g_Engine->GetScene()) {
        g_Engine->GetScene()->RequestStopPlay();
    }
    return 0;
}
int H_FindByTag(lua_State* L) { // hela.find_by_tag(tag) -> table of entities
    lua_newtable(L);
    if (!g_Engine || !g_Engine->GetScene()) return 1;
    const std::string tag = luaL_checkstring(L, 1);
    int idx = 1;
    for (const auto& rec : g_Engine->GetScene()->GetEntities()) {
        if (rec.Tag.HasTag(tag)) {
            PushEntityTable(L, rec.ID);
            lua_rawseti(L, -2, idx++);
        }
    }
    return 1;
}
int H_BindAction(lua_State* L) { // hela.bind_action(actionName, keyOrMouseName [, replaceExisting]) -> bool
    const std::string action = luaL_checkstring(L, 1);
    const std::string keyName = luaL_checkstring(L, 2);
    const bool replace = (lua_gettop(L) >= 3 && lua_toboolean(L, 3) != 0);
    bool ok = Input::BindActionByName(action, keyName, replace);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}
int H_IsInputDown(lua_State* L) { // hela.is_input_down(keyOrMouseName) -> bool (supports keyboard + LMB/RMB/MMB/Mouse4..Mouse8!)
    const int code = Input::CodeFromName(luaL_checkstring(L, 1));
    bool down = false;
    if (code >= INPUT_MOUSE_CODE_OFFSET && code < INPUT_MOUSE_CODE_OFFSET + 8) {
        int btn = code - INPUT_MOUSE_CODE_OFFSET;
        down = (g_Engine && g_Engine->QueryMouse(btn)) || Input::IsMouseButtonPressed(static_cast<MouseCode>(btn));
    } else if (code >= 0) {
        down = (g_Engine && g_Engine->QueryKey(code)) || Input::IsKeyPressed(static_cast<KeyCode>(code));
    }
    lua_pushboolean(L, down ? 1 : 0);
    return 1;
}
int H_InputDisplayName(lua_State* L) { // hela.input_display_name(codeName) -> string
    const int code = Input::CodeFromName(luaL_checkstring(L, 1));
    lua_pushstring(L, Input::DisplayNameFromCode(code).c_str());
    return 1;
}
int H_PollAnyInput(lua_State* L) { // hela.poll_any_input() -> codeName, displayName (or nil)
    std::string codeName, dispName;
    if (Input::PollAnyJustPressed(codeName, dispName)) {
        lua_pushstring(L, codeName.c_str());
        lua_pushstring(L, dispName.c_str());
        return 2;
    }
    lua_pushnil(L);
    return 1;
}
int H_SetEngineBinding(lua_State* L) { // hela.set_engine_binding(actionName, codeName) -> bool
    std::string act = luaL_checkstring(L, 1);
    std::transform(act.begin(), act.end(), act.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const std::string inputName = luaL_checkstring(L, 2);
    const int code = Input::CodeFromName(inputName);
    if (code < 0) { lua_pushboolean(L, 0); return 1; }
    if (act == "move_forward") g_PlayerKeys.MoveForward = code;
    else if (act == "move_backward") g_PlayerKeys.MoveBackward = code;
    else if (act == "move_left") g_PlayerKeys.MoveLeft = code;
    else if (act == "move_right") g_PlayerKeys.MoveRight = code;
    else if (act == "sprint") g_PlayerKeys.Sprint = code;
    else if (act == "crouch") g_PlayerKeys.Crouch = code;
    else if (act == "jump") g_PlayerKeys.Jump = code;
    else if (act == "interact") g_PlayerKeys.Interact = code;
    else if (act == "reload") g_PlayerKeys.Reload = code;
    else if (act == "melee") g_PlayerKeys.Melee = code;
    else if (act == "throw" || act == "grenade") g_PlayerKeys.Throw = code;
    else if (act == "toggle_camera") g_PlayerKeys.ToggleCamera = code;
    else if (act == "swap_shoulder") g_PlayerKeys.SwapShoulder = code;
    else if (act == "fire") g_PlayerKeys.Fire = code;
    else if (act == "aim") g_PlayerKeys.Aim = code;
    Input::BindActionByName(act, inputName, true);
    lua_pushboolean(L, 1);
    return 1;
}
int H_GetEngineBinding(lua_State* L) { // hela.get_engine_binding(actionName) -> codeName
    std::string act = luaL_checkstring(L, 1);
    std::transform(act.begin(), act.end(), act.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    int code = -1;
    if (act == "move_forward") code = g_PlayerKeys.MoveForward;
    else if (act == "move_backward") code = g_PlayerKeys.MoveBackward;
    else if (act == "move_left") code = g_PlayerKeys.MoveLeft;
    else if (act == "move_right") code = g_PlayerKeys.MoveRight;
    else if (act == "sprint") code = g_PlayerKeys.Sprint;
    else if (act == "crouch") code = g_PlayerKeys.Crouch;
    else if (act == "jump") code = g_PlayerKeys.Jump;
    else if (act == "interact") code = g_PlayerKeys.Interact;
    else if (act == "reload") code = g_PlayerKeys.Reload;
    else if (act == "melee") code = g_PlayerKeys.Melee;
    else if (act == "throw" || act == "grenade") code = g_PlayerKeys.Throw;
    else if (act == "toggle_camera") code = g_PlayerKeys.ToggleCamera;
    else if (act == "swap_shoulder") code = g_PlayerKeys.SwapShoulder;
    else if (act == "fire") code = g_PlayerKeys.Fire;
    else if (act == "aim") code = g_PlayerKeys.Aim;
    lua_pushstring(L, Input::NameFromCode(code).c_str());
    return 1;
}
int H_SetAiming(lua_State* L) { // hela.set_aiming(bool)
    if (g_Engine && g_Engine->GetCamera()) {
        g_Engine->GetCamera()->SetAiming(lua_toboolean(L, 1) != 0);
    }
    return 0;
}
int H_IsAiming(lua_State* L) { // hela.is_aiming() -> bool
    lua_pushboolean(L, (g_Engine && g_Engine->GetCamera() && g_Engine->GetCamera()->IsAiming()) ? 1 : 0);
    return 1;
}
int H_GetAimBlend(lua_State* L) { // hela.get_aim_blend() -> float
    lua_pushnumber(L, (g_Engine && g_Engine->GetCamera()) ? g_Engine->GetCamera()->GetAimBlend() : 0.0);
    return 1;
}
int H_SwapShoulder(lua_State* L) { // hela.swap_shoulder()
    (void)L;
    if (g_Engine && g_Engine->GetCamera()) g_Engine->GetCamera()->SwapShoulder();
    return 0;
}
int H_SetShoulder(lua_State* L) { // hela.set_shoulder(side: +1 right / -1 left)
    if (g_Engine && g_Engine->GetCamera()) g_Engine->GetCamera()->SetShoulderSide((float)luaL_checknumber(L, 1));
    return 0;
}
int H_GetShoulder(lua_State* L) { // hela.get_shoulder() -> float
    lua_pushnumber(L, (g_Engine && g_Engine->GetCamera()) ? g_Engine->GetCamera()->GetShoulderSide() : 1.0);
    return 1;
}
int H_ApplyRecoil(lua_State* L) { // hela.apply_recoil(pitchKick, yawKick)
    if (g_Engine && g_Engine->GetCamera()) {
        g_Engine->GetCamera()->ApplyRecoilKick((float)luaL_checknumber(L, 1), (float)luaL_optnumber(L, 2, 0.0));
    }
    return 0;
}
int H_SetAimFovDelta(lua_State* L) { // hela.set_aim_fov_delta(deltaDeg)
    if (g_Engine && g_Engine->GetCamera()) {
        g_Engine->GetCamera()->SetAimFovDelta((float)luaL_checknumber(L, 1));
    }
    return 0;
}
int H_CharacterRightHand(lua_State* L) { // hela.character_right_hand() -> x, y, z
    if (g_Engine && g_Engine->GetCharacter()) {
        Mat4 rh = g_Engine->GetCharacter()->GetRightHandTransform();
        Vec3 p{ rh.m[12], rh.m[13], rh.m[14] };
        if (p.LengthSquared() > 1e-4f) return PushVec3(L, p);
    }
    if (g_Engine && g_Engine->GetCamera()) {
        Vec3 feet = g_Engine->GetCamera()->GetPlayerPosition();
        Vec3 r = g_Engine->GetCamera()->GetRight();
        Vec3 f = g_Engine->GetCamera()->GetFront();
        return PushVec3(L, feet + Vec3{0.0f, 1.32f, 0.0f} + r * 0.24f + f * 0.28f);
    }
    return PushVec3(L, {0.0f, 1.3f, 0.0f});
}
int H_TriggerCharacterRecoil(lua_State* L) { // hela.trigger_character_recoil([strength])
    if (g_Engine && g_Engine->GetCharacter()) {
        g_Engine->GetCharacter()->TriggerGunFire((float)luaL_optnumber(L, 1, 0.35));
    }
    return 0;
}
int H_TriggerCharacterReload(lua_State* L) { // hela.trigger_character_reload()
    (void)L;
    if (g_Engine && g_Engine->GetCharacter()) {
        g_Engine->GetCharacter()->TriggerReload();
    }
    return 0;
}

static float g_SmoothedFps = 60.0f;
static bool  g_VsyncEnabled = true;
static bool  g_FullscreenActive = false;

int H_GetFPS(lua_State* L) {
    lua_pushnumber(L, g_SmoothedFps);
    return 1;
}

int H_SetGraphics(lua_State* L) { // hela.set_graphics(key, value)
    std::string k = luaL_checkstring(L, 1);
    std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const float v = lua_isboolean(L, 2) ? (lua_toboolean(L, 2) ? 1.0f : 0.0f) : static_cast<float>(luaL_checknumber(L, 2));

    Camera3D* cam = g_Engine ? g_Engine->GetCamera() : nullptr;
    Renderer3D* rend = Engine::HasInstance() ? Engine::Get().GetRenderer() : nullptr;
    Window* win = Engine::HasInstance() ? Engine::Get().GetWindow() : nullptr;

    if (k == "fov" && cam) { cam->SetBaseFov(v); }
    else if (k == "sensitivity" && cam) { cam->SetSensitivity(std::clamp(v, 0.01f, 0.80f)); }
    else if (k == "invert_y" && cam) { cam->SetInvertY(v > 0.5f); }
    else if (k == "head_bob" && cam) { cam->SetHeadBobScale(v); }
    else if (k == "camera_shake" && cam) { cam->SetCameraShakeScale(v); }
    else if (k == "tp_distance" && cam) { cam->SetThirdPersonDistance(v); }
    else if (k == "shoulder_side" && cam) { cam->SetShoulderSide(v); }
    else if (k == "vsync") {
        g_VsyncEnabled = (v > 0.5f);
        if (win && win->GetNativeWindow()) glfwSwapInterval(g_VsyncEnabled ? 1 : 0);
    } else if (k == "fullscreen") {
        bool wantFS = (v > 0.5f);
        if (wantFS != g_FullscreenActive) {
            g_FullscreenActive = wantFS;
            if (win) win->ToggleFullscreen(Engine::HasInstance() ? Engine::Get().GetEditor() : nullptr);
        }
    } else if (rend) {
        auto& ug = rend->GetUserGraphicsOverrides();
        ug.Enabled = true;
        if (k == "quality") {
            int q = std::clamp(static_cast<int>(std::round(v)), 0, 3);
            ug.QualityPreset = q;
            if (q == 0) {
                ug.EnableSSAO = false; ug.EnableSSR = false; ug.EnableBloom = true; ug.BloomIntensity = 0.30f;
                ug.EnablePointShadows = false; ug.EnableChromaticAberration = false;
                rend->ApplyQualityPreset("low");
            } else if (q == 1) {
                ug.EnableSSAO = true; ug.SSAOIntensity = 1.0f; ug.EnableSSR = false; ug.EnableBloom = true; ug.BloomIntensity = 0.45f;
                ug.EnablePointShadows = true;
                rend->ApplyQualityPreset("medium");
            } else if (q == 2) {
                ug.EnableSSAO = true; ug.SSAOIntensity = 1.30f; ug.EnableSSR = true; ug.SSRIntensity = 0.42f;
                ug.EnableBloom = true; ug.BloomIntensity = 0.55f; ug.EnablePointShadows = true;
                rend->ApplyQualityPreset("high");
            } else {
                ug.EnableSSAO = true; ug.SSAOIntensity = 1.45f; ug.EnableSSR = true; ug.SSRIntensity = 0.58f;
                ug.EnableBloom = true; ug.BloomIntensity = 0.65f; ug.EnablePointShadows = true;
                rend->ApplyQualityPreset("high");
            }
        }
        else if (k == "ssao") { ug.EnableSSAO = (v > 0.5f); }
        else if (k == "ssao_intensity") { ug.SSAOIntensity = std::clamp(v, 0.0f, 2.5f); }
        else if (k == "ssr") { ug.EnableSSR = (v > 0.5f); }
        else if (k == "ssr_intensity") { ug.SSRIntensity = std::clamp(v, 0.0f, 1.2f); }
        else if (k == "bloom") { ug.EnableBloom = (v > 0.5f); }
        else if (k == "bloom_intensity") { ug.BloomIntensity = std::clamp(v, 0.0f, 1.5f); }
        else if (k == "exposure") { ug.Exposure = std::clamp(v, 0.5f, 2.4f); }
        else if (k == "gamma") { ug.Gamma = std::clamp(v, 1.4f, 3.0f); }
        else if (k == "contrast") { ug.Contrast = std::clamp(v, 0.7f, 1.6f); }
        else if (k == "saturation") { ug.Saturation = std::clamp(v, 0.2f, 1.6f); }
        else if (k == "film_grain") { ug.EnableFilmGrain = (v > 0.5f); }
        else if (k == "film_grain_intensity") { ug.FilmGrainIntensity = std::clamp(v, 0.0f, 0.08f); ug.EnableFilmGrain = (v > 0.001f); }
        else if (k == "chromatic_aberration") { ug.EnableChromaticAberration = (v > 0.0001f); ug.ChromaticAberration = (v > 0.5f) ? 0.0014f : std::clamp(v, 0.0f, 0.008f); }
        else if (k == "point_shadows") { ug.EnablePointShadows = (v > 0.5f); }
        else if (k == "fog_density" && g_Engine && g_Engine->GetScene()) { g_Engine->GetScene()->SetFogDensity(std::clamp(v, 0.0f, 1.5f)); }
    }
    return 0;
}

int H_GetGraphics(lua_State* L) { // hela.get_graphics(key) -> number
    std::string k = luaL_checkstring(L, 1);
    std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    Camera3D* cam = g_Engine ? g_Engine->GetCamera() : nullptr;
    Renderer3D* rend = Engine::HasInstance() ? Engine::Get().GetRenderer() : nullptr;
    float out = 0.0f;
    if (k == "fov" && cam) out = cam->GetBaseFov();
    else if (k == "sensitivity" && cam) out = cam->GetSensitivity();
    else if (k == "invert_y" && cam) out = cam->GetInvertY() ? 1.0f : 0.0f;
    else if (k == "head_bob" && cam) out = cam->GetHeadBobScale();
    else if (k == "camera_shake" && cam) out = cam->GetCameraShakeScale();
    else if (k == "tp_distance" && cam) out = cam->GetThirdPersonDistance();
    else if (k == "shoulder_side" && cam) out = cam->GetShoulderSide();
    else if (k == "vsync") out = g_VsyncEnabled ? 1.0f : 0.0f;
    else if (k == "fullscreen") out = g_FullscreenActive ? 1.0f : 0.0f;
    else if (rend) {
        const auto& ug = rend->GetUserGraphicsOverrides();
        if (k == "quality") out = static_cast<float>(ug.QualityPreset);
        else if (k == "ssao") out = ug.EnableSSAO ? 1.0f : 0.0f;
        else if (k == "ssao_intensity") out = ug.SSAOIntensity;
        else if (k == "ssr") out = ug.EnableSSR ? 1.0f : 0.0f;
        else if (k == "ssr_intensity") out = ug.SSRIntensity;
        else if (k == "bloom") out = ug.EnableBloom ? 1.0f : 0.0f;
        else if (k == "bloom_intensity") out = ug.BloomIntensity;
        else if (k == "exposure") out = ug.Exposure;
        else if (k == "gamma") out = ug.Gamma;
        else if (k == "contrast") out = ug.Contrast;
        else if (k == "saturation") out = ug.Saturation;
        else if (k == "film_grain") out = ug.EnableFilmGrain ? 1.0f : 0.0f;
        else if (k == "film_grain_intensity") out = ug.FilmGrainIntensity;
        else if (k == "chromatic_aberration") out = ug.EnableChromaticAberration ? 1.0f : 0.0f;
        else if (k == "point_shadows") out = ug.EnablePointShadows ? 1.0f : 0.0f;
    }
    lua_pushnumber(L, out);
    return 1;
}

static std::string SettingsConfigPath() {
    const std::string p = GetWritableDataPath("saves/acheron_user_settings.dat");
    std::error_code ec;
    const auto parent = std::filesystem::path(p).parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent, ec);
    return p;
}
int H_MouseDelta(lua_State* L) { // hela.mouse_delta() -> dx, dy
    Vec2 d = Input::GetMouseDelta();
    lua_pushnumber(L, d.x);
    lua_pushnumber(L, d.y);
    return 2;
}
int H_MouseScroll(lua_State* L) { // hela.mouse_scroll() -> scrollY
    lua_pushnumber(L, Input::GetMouseScroll());
    return 1;
}
int H_IsGamepadConnected(lua_State* L) { // hela.is_gamepad_connected([slot]) -> bool
    int slot = static_cast<int>(luaL_optinteger(L, 1, 0));
    int joy = GLFW_JOYSTICK_1 + std::clamp(slot, 0, 15);
    lua_pushboolean(L, (glfwJoystickPresent(joy) == GLFW_TRUE && glfwJoystickIsGamepad(joy) == GLFW_TRUE) ? 1 : 0);
    return 1;
}
int H_GamepadAxis(lua_State* L) { // hela.gamepad_axis(axisNameOrIdx [, slot]) -> float
    int axis = -1;
    if (lua_type(L, 1) == LUA_TNUMBER) {
        axis = static_cast<int>(lua_tointeger(L, 1));
    } else {
        std::string a = luaL_checkstring(L, 1);
        std::transform(a.begin(), a.end(), a.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (a == "left_x" || a == "lx") axis = GLFW_GAMEPAD_AXIS_LEFT_X;
        else if (a == "left_y" || a == "ly") axis = GLFW_GAMEPAD_AXIS_LEFT_Y;
        else if (a == "right_x" || a == "rx") axis = GLFW_GAMEPAD_AXIS_RIGHT_X;
        else if (a == "right_y" || a == "ry") axis = GLFW_GAMEPAD_AXIS_RIGHT_Y;
        else if (a == "left_trigger" || a == "lt") axis = GLFW_GAMEPAD_AXIS_LEFT_TRIGGER;
        else if (a == "right_trigger" || a == "rt") axis = GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER;
    }
    int slot = static_cast<int>(luaL_optinteger(L, 2, 0));
    int joy = GLFW_JOYSTICK_1 + std::clamp(slot, 0, 15);
    GLFWgamepadstate state{};
    if (axis >= 0 && axis <= GLFW_GAMEPAD_AXIS_LAST && glfwJoystickIsGamepad(joy) && glfwGetGamepadState(joy, &state)) {
        lua_pushnumber(L, state.axes[axis]);
    } else {
        lua_pushnumber(L, 0.0);
    }
    return 1;
}
int H_GamepadButton(lua_State* L) { // hela.gamepad_button(btnNameOrIdx [, slot]) -> bool
    int btn = -1;
    if (lua_type(L, 1) == LUA_TNUMBER) {
        btn = static_cast<int>(lua_tointeger(L, 1));
    } else {
        std::string b = luaL_checkstring(L, 1);
        std::transform(b.begin(), b.end(), b.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (b == "a" || b == "cross") btn = GLFW_GAMEPAD_BUTTON_A;
        else if (b == "b" || b == "circle") btn = GLFW_GAMEPAD_BUTTON_B;
        else if (b == "x" || b == "square") btn = GLFW_GAMEPAD_BUTTON_X;
        else if (b == "y" || b == "triangle") btn = GLFW_GAMEPAD_BUTTON_Y;
        else if (b == "lb" || b == "left_bumper") btn = GLFW_GAMEPAD_BUTTON_LEFT_BUMPER;
        else if (b == "rb" || b == "right_bumper") btn = GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER;
        else if (b == "back" || b == "select") btn = GLFW_GAMEPAD_BUTTON_BACK;
        else if (b == "start") btn = GLFW_GAMEPAD_BUTTON_START;
        else if (b == "guide") btn = GLFW_GAMEPAD_BUTTON_GUIDE;
        else if (b == "left_thumb" || b == "l3") btn = GLFW_GAMEPAD_BUTTON_LEFT_THUMB;
        else if (b == "right_thumb" || b == "r3") btn = GLFW_GAMEPAD_BUTTON_RIGHT_THUMB;
        else if (b == "dpad_up") btn = GLFW_GAMEPAD_BUTTON_DPAD_UP;
        else if (b == "dpad_right") btn = GLFW_GAMEPAD_BUTTON_DPAD_RIGHT;
        else if (b == "dpad_down") btn = GLFW_GAMEPAD_BUTTON_DPAD_DOWN;
        else if (b == "dpad_left") btn = GLFW_GAMEPAD_BUTTON_DPAD_LEFT;
    }
    int slot = static_cast<int>(luaL_optinteger(L, 2, 0));
    int joy = GLFW_JOYSTICK_1 + std::clamp(slot, 0, 15);
    GLFWgamepadstate state{};
    bool pressed = (btn >= 0 && btn <= GLFW_GAMEPAD_BUTTON_LAST && glfwJoystickIsGamepad(joy) &&
                    glfwGetGamepadState(joy, &state) && state.buttons[btn] == GLFW_PRESS);
    lua_pushboolean(L, pressed ? 1 : 0);
    return 1;
}
int H_SetDefaultControls(lua_State* L) { // hela.set_default_controls(enabled)
    if (g_Engine && g_Engine->GetScene()) {
        g_Engine->GetScene()->SetUseDefaultShowcaseControls(lua_toboolean(L, 1) != 0);
    }
    return 0;
}
int H_GetDefaultControls(lua_State* L) { // hela.get_default_controls() -> bool
    bool enabled = (!g_Engine || !g_Engine->GetScene()) ? true : g_Engine->GetScene()->UseDefaultShowcaseControls();
    lua_pushboolean(L, enabled ? 1 : 0);
    return 1;
}

int H_UIButtonClicked(lua_State* L) { // hela.ui_button_clicked(nameOrEvent) -> bool
    if (!g_Engine || !g_Engine->GetScene()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const char* key = luaL_checkstring(L, 1);
    bool clicked = g_Engine->GetScene()->ConsumeUIButtonClicked(key);
    lua_pushboolean(L, clicked ? 1 : 0);
    return 1;
}

int H_CanvasLoad(lua_State* L) { // hela.canvas_load(path) -> bool
    if (!g_Engine || !g_Engine->GetScene()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const char* path = luaL_checkstring(L, 1);
    auto& canvas = g_Engine->GetScene()->GetHUDCanvas();
    const bool ok = canvas.Load(path);
    if (ok) {
        canvas.Enabled = true;
        g_Engine->GetScene()->SetHUDCanvasEnabled(true);
    }
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int H_CanvasClear(lua_State* L) { // hela.canvas_clear()
    (void)L;
    if (g_Engine && g_Engine->GetScene()) {
        g_Engine->GetScene()->GetHUDCanvas().Clear();
    }
    return 0;
}

int H_CanvasSetEnabled(lua_State* L) { // hela.canvas_set_enabled(bool)
    if (g_Engine && g_Engine->GetScene()) {
        const bool enabled = (lua_toboolean(L, 1) != 0);
        g_Engine->GetScene()->SetHUDCanvasEnabled(enabled);
        g_Engine->GetScene()->GetHUDCanvas().Enabled = enabled;
    }
    return 0;
}

int H_CanvasIsEnabled(lua_State* L) { // hela.canvas_is_enabled() -> bool
    const bool enabled = g_Engine && g_Engine->GetScene() &&
                         g_Engine->GetScene()->IsHUDCanvasEnabled() &&
                         g_Engine->GetScene()->GetHUDCanvas().Enabled;
    lua_pushboolean(L, enabled ? 1 : 0);
    return 1;
}

int H_CanvasSetProgress(lua_State* L) { // hela.canvas_set_progress(name, value)
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    const char* name = luaL_checkstring(L, 1);
    float val = (float)luaL_checknumber(L, 2);
    g_Engine->GetScene()->GetHUDCanvas().SetElementValue(name, val);
    return 0;
}

int H_CanvasSetText(lua_State* L) { // hela.canvas_set_text(name, text)
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    const char* name = luaL_checkstring(L, 1);
    const char* text = luaL_checkstring(L, 2);
    g_Engine->GetScene()->GetHUDCanvas().SetElementText(name, text);
    return 0;
}

int H_CanvasSetInputText(lua_State* L) { // hela.canvas_set_input_text(name, text)
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    const char* name = luaL_checkstring(L, 1);
    const char* text = luaL_checkstring(L, 2);
    g_Engine->GetScene()->GetHUDCanvas().SetElementInputText(name, text);
    return 0;
}

int H_CanvasSetVisible(lua_State* L) { // hela.canvas_set_visible(name, bool)
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    const char* name = luaL_checkstring(L, 1);
    bool vis = lua_toboolean(L, 2) != 0;
    g_Engine->GetScene()->GetHUDCanvas().SetElementVisible(name, vis);
    return 0;
}

int H_CanvasSetColor(lua_State* L) { // hela.canvas_set_color(name, r, g, b [, a])
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    const char* name = luaL_checkstring(L, 1);
    float r = (float)luaL_checknumber(L, 2);
    float g = (float)luaL_checknumber(L, 3);
    float b = (float)luaL_checknumber(L, 4);
    float a = (float)luaL_optnumber(L, 5, 1.0);
    g_Engine->GetScene()->GetHUDCanvas().SetElementColor(name, {r, g, b, a});
    return 0;
}

int H_CanvasSetTexture(lua_State* L) { // hela.canvas_set_texture(name, texturePath)
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    const char* name = luaL_checkstring(L, 1);
    const char* path = luaL_checkstring(L, 2);
    g_Engine->GetScene()->GetHUDCanvas().SetElementTexture(name, path);
    return 0;
}

int H_CanvasGetValue(lua_State* L) { // hela.canvas_get_value(name [, fallback]) -> number
    const float fb = (float)luaL_optnumber(L, 2, 0.0);
    if (!g_Engine || !g_Engine->GetScene()) {
        lua_pushnumber(L, fb);
        return 1;
    }
    const char* name = luaL_checkstring(L, 1);
    lua_pushnumber(L, g_Engine->GetScene()->GetHUDCanvas().GetElementValue(name, fb));
    return 1;
}

int H_CanvasGetToggle(lua_State* L) { // hela.canvas_get_toggle(name [, fallback]) -> bool
    const bool fb = lua_isboolean(L, 2) ? (lua_toboolean(L, 2) != 0) : false;
    if (!g_Engine || !g_Engine->GetScene()) {
        lua_pushboolean(L, fb ? 1 : 0);
        return 1;
    }
    const char* name = luaL_checkstring(L, 1);
    lua_pushboolean(L, g_Engine->GetScene()->GetHUDCanvas().GetElementToggle(name, fb) ? 1 : 0);
    return 1;
}

int H_CanvasGetText(lua_State* L) { // hela.canvas_get_text(name [, fallback]) -> string
    const char* fb = luaL_optstring(L, 2, "");
    if (!g_Engine || !g_Engine->GetScene()) {
        lua_pushstring(L, fb);
        return 1;
    }
    const char* name = luaL_checkstring(L, 1);
    std::string txt = g_Engine->GetScene()->GetHUDCanvas().GetElementText(name, fb);
    lua_pushlstring(L, txt.data(), txt.size());
    return 1;
}

int H_CanvasNotify(lua_State* L) { // hela.canvas_notify(name, text [, duration])
    if (!g_Engine || !g_Engine->GetScene()) return 0;
    const char* name = luaL_checkstring(L, 1);
    const char* text = luaL_checkstring(L, 2);
    float dur = (float)luaL_optnumber(L, 3, 3.0);
    g_Engine->GetScene()->GetHUDCanvas().ShowNotification(name, text, dur);
    return 0;
}
int H_SetCursorVisible(lua_State* L) {
    if (g_Engine && g_Engine->GetScene()) {
        g_Engine->GetScene()->SetCursorVisible(lua_toboolean(L, 1) != 0);
    }
    return 0;
}
int H_IsCursorVisible(lua_State* L) {
    lua_pushboolean(L, g_Engine && g_Engine->GetScene() && g_Engine->GetScene()->IsCursorVisible());
    return 1;
}

// ---- Particle VFX & Environment Atmosphere bindings -------------------------
int H_SpawnSparks(lua_State* L) { // hela.spawn_sparks(x, y, z [, r, g, b, count])
    if (g_Engine && g_Engine->GetParticleSystem()) {
        Vec3 pos = { (float)luaL_checknumber(L, 1), (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3) };
        Vec4 col = {
            (float)luaL_optnumber(L, 4, 1.0),
            (float)luaL_optnumber(L, 5, 0.78),
            (float)luaL_optnumber(L, 6, 0.25),
            1.0f
        };
        int count = (int)luaL_optinteger(L, 7, 35);
        g_Engine->GetParticleSystem()->SpawnImpactSparks(pos, {0.0f, 1.0f, 0.0f}, col, count);
    }
    return 0;
}
int H_SpawnShockwave(lua_State* L) { // hela.spawn_shockwave(x, y, z [, r, g, b])
    if (g_Engine && g_Engine->GetParticleSystem()) {
        Vec3 pos = { (float)luaL_checknumber(L, 1), (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3) };
        Vec4 col = {
            (float)luaL_optnumber(L, 4, 0.25),
            (float)luaL_optnumber(L, 5, 0.85),
            (float)luaL_optnumber(L, 6, 1.00),
            1.0f
        };
        g_Engine->GetParticleSystem()->SpawnShockwaveRing(pos, {0.0f, 1.0f, 0.0f}, col);
    }
    return 0;
}
int H_SpawnExplosion(lua_State* L) { // hela.spawn_explosion(x, y, z [, count])
    if (g_Engine && g_Engine->GetParticleSystem()) {
        Vec3 pos = { (float)luaL_checknumber(L, 1), (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3) };
        int count = (int)luaL_optinteger(L, 4, 45);
        g_Engine->GetParticleSystem()->TriggerBrazierEmberBlast(pos, count);
    }
    return 0;
}
int H_SpawnTracer(lua_State* L) { // hela.spawn_tracer(x1, y1, z1, x2, y2, z2 [, r, g, b])
    if (g_Engine && g_Engine->GetParticleSystem()) {
        Vec3 p1 = { (float)luaL_checknumber(L, 1), (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3) };
        Vec3 p2 = { (float)luaL_checknumber(L, 4), (float)luaL_checknumber(L, 5), (float)luaL_checknumber(L, 6) };
        Vec4 col = {
            (float)luaL_optnumber(L, 7, 1.0),
            (float)luaL_optnumber(L, 8, 0.88),
            (float)luaL_optnumber(L, 9, 0.45),
            1.0f
        };
        g_Engine->GetParticleSystem()->SpawnBulletTracer(p1, p2, col);
    }
    return 0;
}
int H_SetTimeOfDay(lua_State* L) {
    if (g_Engine && g_Engine->GetScene()) {
        g_Engine->GetScene()->SetTimeOfDay((float)luaL_checknumber(L, 1));
    }
    return 0;
}
int H_GetTimeOfDay(lua_State* L) {
    lua_pushnumber(L, (g_Engine && g_Engine->GetScene()) ? g_Engine->GetScene()->GetTimeOfDay() : 17.2f);
    return 1;
}
int H_SetFog(lua_State* L) {
    if (g_Engine && g_Engine->GetScene()) {
        g_Engine->GetScene()->SetFogDensity((float)luaL_checknumber(L, 1));
    }
    return 0;
}
int H_GetFog(lua_State* L) {
    lua_pushnumber(L, (g_Engine && g_Engine->GetScene()) ? g_Engine->GetScene()->GetFogDensity() : 0.85f);
    return 1;
}
int H_SetSunIntensity(lua_State* L) {
    if (g_Engine && g_Engine->GetScene()) {
        g_Engine->GetScene()->SetSunIntensity((float)luaL_checknumber(L, 1));
    }
    return 0;
}
int H_GetSunIntensity(lua_State* L) {
    lua_pushnumber(L, (g_Engine && g_Engine->GetScene()) ? g_Engine->GetScene()->GetSunIntensity() : 1.0f);
    return 1;
}
int H_SetWeather(lua_State* L) { // hela.set_weather("clear"|"overcast"|"rain"|"storm"|"snow" [, intensity])
    Renderer3D* renderer = Engine::HasInstance() ? Engine::Get().GetRenderer() : nullptr;
    if (!renderer) return 0;
    std::string mode = luaL_checkstring(L, 1);
    std::transform(mode.begin(), mode.end(), mode.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    float intensity = static_cast<float>(luaL_optnumber(L, 2, 1.0));
    WeatherType wt = WeatherType::Clear;
    if (mode == "overcast") wt = WeatherType::Overcast;
    else if (mode == "rain") wt = WeatherType::Rain;
    else if (mode == "storm") wt = WeatherType::Storm;
    else if (mode == "snow") wt = WeatherType::Snow;
    renderer->SetWeather(wt, intensity);
    return 0;
}
int H_TriggerLightning(lua_State* L) { // hela.trigger_lightning([intensity [, playAudio]])
    Renderer3D* renderer = Engine::HasInstance() ? Engine::Get().GetRenderer() : nullptr;
    if (renderer) {
        renderer->TriggerLightning(static_cast<float>(luaL_optnumber(L, 1, 1.15)));
    }
    bool playAudio = lua_isnoneornil(L, 2) ? true : (lua_toboolean(L, 2) != 0);
    if (playAudio && g_Engine && g_Engine->GetAudioEngine()) {
        g_Engine->GetAudioEngine()->PlaySoundFile("assets/audio/freesound/lightning_crack_thunder.wav", 0.90f);
    }
    return 0;
}
int H_SetFogTint(lua_State* L) { // hela.set_fog_tint(r, g, b [, enabled, heightFalloff, baseHeight])
    Renderer3D* renderer = Engine::HasInstance() ? Engine::Get().GetRenderer() : nullptr;
    if (!renderer) return 0;
    renderer->SetFogCustomTint({ (float)luaL_checknumber(L, 1), (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3) });
    renderer->SetUseCustomFogTint(lua_isnoneornil(L, 4) ? true : (lua_toboolean(L, 4) != 0));
    if (lua_gettop(L) >= 5 && !lua_isnil(L, 5)) renderer->SetFogHeightFalloff((float)luaL_checknumber(L, 5));
    if (lua_gettop(L) >= 6 && !lua_isnil(L, 6)) renderer->SetFogBaseHeight((float)luaL_checknumber(L, 6));
    return 0;
}
int H_SetTimeCycle(lua_State* L) { // hela.set_time_cycle(enabled [, speed])
    Renderer3D* renderer = Engine::HasInstance() ? Engine::Get().GetRenderer() : nullptr;
    if (!renderer) return 0;
    renderer->SetTimeCycle(lua_toboolean(L, 1) != 0);
    if (lua_gettop(L) >= 2 && !lua_isnil(L, 2)) renderer->SetTimeSpeed((float)luaL_checknumber(L, 2));
    return 0;
}

int H_GenerateBiome(lua_State* L) { // hela.generate_biome(seed [, preset [, worldSize [, heightScale]]]) -> bool
    if (!g_Engine || !g_Engine->GetScene()) { lua_pushboolean(L, 0); return 1; }
    BiomeGenConfig cfg{};
    cfg.Seed = static_cast<int>(luaL_optinteger(L, 1, 1889));
    cfg.Preset = ProceduralBiomeGenerator::ParsePresetName(luaL_optstring(L, 2, "upcountry"));
    cfg.WorldSize = static_cast<float>(luaL_optnumber(L, 3, 140.0));
    cfg.HeightScale = static_cast<float>(luaL_optnumber(L, 4, 18.0));
    Renderer3D* renderer = Engine::HasInstance() ? Engine::Get().GetRenderer() : nullptr;
    auto res = ProceduralBiomeGenerator::Generate(cfg, *g_Engine->GetScene(), renderer);
    lua_pushboolean(L, res.Success ? 1 : 0);
    return 1;
}

int H_GenerateWfc(lua_State* L) { // hela.generate_wfc(seed [, kit [, width [, depth [, floors]]]]) -> bool
    if (!g_Engine || !g_Engine->GetScene()) { lua_pushboolean(L, 0); return 1; }
    WfcConfig cfg{};
    cfg.Seed = static_cast<int>(luaL_optinteger(L, 1, 2026));
    cfg.Kit = WaveFunctionCollapse::ParseKitName(luaL_optstring(L, 2, "outpost"));
    cfg.Width = static_cast<int>(luaL_optinteger(L, 3, 7));
    cfg.Depth = static_cast<int>(luaL_optinteger(L, 4, 7));
    cfg.Floors = static_cast<int>(luaL_optinteger(L, 5, 2));
    Renderer3D* renderer = Engine::HasInstance() ? Engine::Get().GetRenderer() : nullptr;
    auto res = WaveFunctionCollapse::GenerateAndSpawn(cfg, *g_Engine->GetScene(), renderer);
    lua_pushboolean(L, res.Success ? 1 : 0);
    return 1;
}

// ---- Audio & Music bindings -------------------------------------------------
int H_PlaySound(lua_State* L) { // hela.play_sound(path [, volume [, x, y, z]]) -> bool
    if (!g_Engine || !g_Engine->GetAudioEngine()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const std::string path = luaL_checkstring(L, 1);
    float volume = (float)luaL_optnumber(L, 2, 1.0);
    bool ok = false;
    if (lua_gettop(L) >= 5) {
        Vec3 pos = { (float)luaL_checknumber(L, 3), (float)luaL_checknumber(L, 4), (float)luaL_checknumber(L, 5) };
        ok = g_Engine->GetAudioEngine()->PlaySoundFile3D(path, pos, volume);
    } else {
        ok = g_Engine->GetAudioEngine()->PlaySoundFile(path, volume);
    }
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int H_PlayMusic(lua_State* L) { // hela.play_music(path [, volume, loop]) -> bool
    if (!g_Engine || !g_Engine->GetAudioEngine()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const std::string path = luaL_checkstring(L, 1);
    float volume = (float)luaL_optnumber(L, 2, 0.5);
    bool loop = lua_isnoneornil(L, 3) ? true : (lua_toboolean(L, 3) != 0);
    bool ok = g_Engine->GetAudioEngine()->PlayMusicFile(path, volume, loop);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int H_StopMusic(lua_State* L) {
    (void)L;
    if (g_Engine && g_Engine->GetAudioEngine()) {
        g_Engine->GetAudioEngine()->StopMusic();
    }
    return 0;
}

static AudioBus AudioBusFromString(const std::string& name) {
    if (name == "sfx" || name == "SFX") return AudioBus::SFX;
    if (name == "music" || name == "Music" || name == "ambiance" || name == "Ambiance") return AudioBus::Music;
    if (name == "dialogue" || name == "Dialogue" || name == "voice" || name == "Voice") return AudioBus::Dialogue;
    return AudioBus::Master;
}

int H_SetAudioBusVolume(lua_State* L) { // hela.set_audio_bus_volume(bus, volume)
    if (!g_Engine || !g_Engine->GetAudioEngine()) return 0;
    AudioBus bus = AudioBus::Master;
    if (lua_type(L, 1) == LUA_TNUMBER) {
        bus = static_cast<AudioBus>(lua_tointeger(L, 1));
    } else {
        bus = AudioBusFromString(luaL_checkstring(L, 1));
    }
    float vol = static_cast<float>(luaL_checknumber(L, 2));
    g_Engine->GetAudioEngine()->SetBusVolume(bus, vol);
    return 0;
}

int H_GetAudioBusVolume(lua_State* L) { // hela.get_audio_bus_volume(bus) -> number
    if (!g_Engine || !g_Engine->GetAudioEngine()) {
        lua_pushnumber(L, 1.0);
        return 1;
    }
    AudioBus bus = AudioBus::Master;
    if (lua_type(L, 1) == LUA_TNUMBER) {
        bus = static_cast<AudioBus>(lua_tointeger(L, 1));
    } else {
        bus = AudioBusFromString(luaL_checkstring(L, 1));
    }
    lua_pushnumber(L, g_Engine->GetAudioEngine()->GetBusVolume(bus));
    return 1;
}

int H_TriggerAudioDucking(lua_State* L) { // hela.trigger_audio_ducking([amount = 0.35], [duration = 2.5])
    if (!g_Engine || !g_Engine->GetAudioEngine()) return 0;
    float amount = (lua_gettop(L) >= 1 && !lua_isnil(L, 1)) ? static_cast<float>(lua_tonumber(L, 1)) : 0.35f;
    float duration = (lua_gettop(L) >= 2 && !lua_isnil(L, 2)) ? static_cast<float>(lua_tonumber(L, 2)) : 2.5f;
    g_Engine->GetAudioEngine()->TriggerDucking(amount, duration);
    return 0;
}

int H_PlayDialogue(lua_State* L) { // hela.play_dialogue(path [, volume, duckMusic]) -> bool
    if (!g_Engine || !g_Engine->GetAudioEngine()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const std::string path = luaL_checkstring(L, 1);
    float volume = (float)luaL_optnumber(L, 2, 1.0);
    bool duck = lua_isnoneornil(L, 3) ? true : (lua_toboolean(L, 3) != 0);
    bool ok = g_Engine->GetAudioEngine()->PlayDialogue(path, volume, duck);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

// ---- Persistent Save/Load bindings (per-level save files) -------------------
// Save data used to live in one global plaintext savegame.dat keyed only by key
// name, so two levels sharing a key silently overwrote each other and any value
// containing '=' or a newline corrupted the file format.
constexpr const char* kLegacySaveFilePath = "savegame.dat";
static int g_ActiveSaveSlot = 1;

std::string MakeSavePath(const std::string& scenePath, int slot = -1) {
    int s = (slot >= 0) ? slot : g_ActiveSaveSlot;
    std::string stem = scenePath.empty() ? "sandbox" : std::filesystem::path(scenePath).stem().string();
    if (stem.empty()) stem = "sandbox";
    std::string rel;
    if (s == 0) {
        rel = "saves/" + stem + "_checkpoint.dat";
    } else if (s == 1) {
        rel = "saves/" + stem + ".dat";
    } else {
        rel = "saves/" + stem + "_slot" + std::to_string(s) + ".dat";
    }
    const std::string resolved = GetWritableDataPath(rel);
    std::error_code ec;
    const auto parent = std::filesystem::path(resolved).parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent, ec);
    return resolved;
}

std::string CurrentSavePath() {
    if (g_Engine && g_Engine->GetScene()) {
        return MakeSavePath(g_Engine->GetScene()->GetCurrentScenePath());
    }
    return MakeSavePath(std::string());
}

std::string EscapeSaveValue(const std::string& value) {
    std::string out;
    out.reserve(value.size());
    for (char c : value) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '=':  out += "\\e"; break;
            default:   out += c; break;
        }
    }
    return out;
}

std::string UnescapeSaveValue(const std::string& value) {
    std::string out;
    out.reserve(value.size());
    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '\\' && i + 1 < value.size()) {
            const char next = value[++i];
            if (next == 'n') out += '\n';
            else if (next == 'r') out += '\r';
            else if (next == 'e') out += '=';
            else out += next;
        } else {
            out += value[i];
        }
    }
    return out;
}

static bool IsValidSaveKey(const std::string& key) {
    if (key.empty() || key.size() > 128) return false;
    for (char c : key) {
        const unsigned char uc = static_cast<unsigned char>(c);
        const bool ok = (uc >= 'a' && uc <= 'z') || (uc >= 'A' && uc <= 'Z') ||
                        (uc >= '0' && uc <= '9') || c == '_' || c == '-' || c == '.' || c == ' ';
        if (!ok) return false;
    }
    return true;
}

bool ReadSaveFile(const std::string& path, std::map<std::string, std::string>& data) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return false;
    std::string line;
    bool anyValid = false;
    while (std::getline(in, line)) {
        auto eq = line.find('=');
        if (eq != std::string::npos && eq > 0) {
            const std::string key = line.substr(0, eq);
            if (!IsValidSaveKey(key)) continue;     // skip corrupt lines instead of accepting them
            data[key] = UnescapeSaveValue(line.substr(eq + 1));
            anyValid = true;
        }
    }
    if (!anyValid) {
        // File exists but contained no parseable entries - treat as corrupt.
        in.clear();
        std::error_code ec;
        const bool nonEmpty = std::filesystem::exists(path, ec) && std::filesystem::file_size(path, ec) > 0;
        if (nonEmpty) return false;
    }
    return true;
}

std::map<std::string, std::string> ReadSaveDataMap(const std::string& specificPath = "") {
    std::map<std::string, std::string> data;
    const std::string primary = specificPath.empty() ? CurrentSavePath() : specificPath;
    if (!ReadSaveFile(primary, data)) {
        data.clear();
        if (!ReadSaveFile(primary + ".bak", data)) {   // crash-safe backup of the last good save
            data.clear();
            if (g_ActiveSaveSlot <= 1 && specificPath.empty()) {
                std::string sceneStem = (g_Engine && g_Engine->GetScene()) ?
                    std::filesystem::path(g_Engine->GetScene()->GetCurrentScenePath()).stem().string() : "sandbox";
                if (sceneStem.empty()) sceneStem = "sandbox";
                std::string slot1Path = GetReadableDataPath("saves/" + sceneStem + "_slot1.dat");
                if (!ReadSaveFile(slot1Path, data)) {
                    data.clear();
                    ReadSaveFile(GetReadableDataPath(kLegacySaveFilePath), data);     // read-only migration fallback
                }
            }
        }
    }
    return data;
}

bool WriteSaveDataMap(const std::map<std::string, std::string>& data, const std::string& specificPath = "") {
    const std::string path = specificPath.empty() ? CurrentSavePath() : specificPath;
    std::error_code ec;

    // 1) write to a temp file first (never truncate the live save in place)
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) return false;
        for (const auto& [k, v] : data) {
            if (!IsValidSaveKey(k)) return false;        // refuse to persist an unusable entry
            out << k << "=" << EscapeSaveValue(v) << "\n";
        }
        out.flush();
        if (!out.good()) return false;
    }

    // 2) keep the last known-good save as a .bak
    if (std::filesystem::exists(path, ec)) {
        std::filesystem::copy_file(path, path + ".bak", std::filesystem::copy_options::overwrite_existing, ec);
    }

    // 3) atomically rename temp -> live save (same volume rename)
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return false;
    }
    return true;
}

// In-memory blackboard shared by every script of the running scene (reset on ScriptEngine::Start).
// Unlike save_data this never touches disk, so it is safe to call every frame (enemy squad alerts, HUD state).
static std::unordered_map<std::string, double> g_Blackboard;

int H_SetGlobal(lua_State* L) { // hela.set_global(key, number|boolean)
    const std::string key = luaL_checkstring(L, 1);
    double v = 0.0;
    if (lua_isboolean(L, 2)) v = lua_toboolean(L, 2) ? 1.0 : 0.0;
    else v = luaL_checknumber(L, 2);
    g_Blackboard[key] = v;
    return 0;
}

int H_GetGlobal(lua_State* L) { // hela.get_global(key [, default]) -> number
    const std::string key = luaL_checkstring(L, 1);
    auto it = g_Blackboard.find(key);
    if (it != g_Blackboard.end()) { lua_pushnumber(L, it->second); return 1; }
    if (lua_gettop(L) >= 2) { lua_pushvalue(L, 2); return 1; }
    lua_pushnil(L);
    return 1;
}

int H_SaveData(lua_State* L) { // hela.save_data(key, value) -> bool
    const std::string key = luaL_checkstring(L, 1);
    size_t len = 0;
    const char* valStr = luaL_tolstring(L, 2, &len);
    std::string val(valStr ? valStr : "", len);
    lua_pop(L, 1);

    auto data = ReadSaveDataMap();
    data[key] = val;
    lua_pushboolean(L, WriteSaveDataMap(data) ? 1 : 0);
    return 1;
}

int H_LoadData(lua_State* L) { // hela.load_data(key [, default]) -> string|number|nil
    const std::string key = luaL_checkstring(L, 1);
    auto data = ReadSaveDataMap();
    auto it = data.find(key);
    if (it == data.end()) {
        if (lua_gettop(L) >= 2) {
            lua_pushvalue(L, 2);
            return 1;
        }
        lua_pushnil(L);
        return 1;
    }
    // If default was numeric or value parses cleanly as number when requested, return string or number:
    if (lua_gettop(L) >= 2 && lua_isnumber(L, 2)) {
        try {
            double num = std::stod(it->second);
            lua_pushnumber(L, num);
            return 1;
        } catch (...) {}
    }
    lua_pushstring(L, it->second.c_str());
    return 1;
}

int H_ClearSaveData(lua_State* L) {
    std::map<std::string, std::string> empty;
    lua_pushboolean(L, WriteSaveDataMap(empty) ? 1 : 0);
    return 1;
}
int H_SaveSetting(lua_State* L) { // hela.save_setting(key, value) -> bool
    const std::string key = luaL_checkstring(L, 1);
    size_t len = 0;
    const char* valStr = luaL_tolstring(L, 2, &len);
    std::string val(valStr ? valStr : "", len);
    lua_pop(L, 1);
    const std::string cfgPath = SettingsConfigPath();
    auto data = ReadSaveDataMap(cfgPath);
    data[key] = val;
    lua_pushboolean(L, WriteSaveDataMap(data, cfgPath) ? 1 : 0);
    return 1;
}
int H_LoadSetting(lua_State* L) { // hela.load_setting(key [, default]) -> string|number|nil
    const std::string key = luaL_checkstring(L, 1);
    const std::string cfgPath = SettingsConfigPath();
    auto data = ReadSaveDataMap(cfgPath);
    auto it = data.find(key);
    if (it == data.end()) {
        if (lua_gettop(L) >= 2) { lua_pushvalue(L, 2); return 1; }
        lua_pushnil(L);
        return 1;
    }
    if (lua_gettop(L) >= 2 && lua_isnumber(L, 2)) {
        try { lua_pushnumber(L, std::stod(it->second)); return 1; } catch (...) {}
    }
    lua_pushstring(L, it->second.c_str());
    return 1;
}
int H_SaveSettingsTable(lua_State* L) { // hela.save_settings_table(tbl) -> bool (batch atomic write!)
    luaL_checktype(L, 1, LUA_TTABLE);
    const std::string cfgPath = SettingsConfigPath();
    auto data = ReadSaveDataMap(cfgPath);
    lua_pushnil(L);
    while (lua_next(L, 1) != 0) {
        if (lua_isstring(L, -2)) {
            std::string k = lua_tostring(L, -2);
            size_t len = 0;
            const char* vs = luaL_tolstring(L, -1, &len);
            data[k] = std::string(vs ? vs : "", len);
            lua_pop(L, 1); // pop tolstring
        }
        lua_pop(L, 1); // pop value
    }
    lua_pushboolean(L, WriteSaveDataMap(data, cfgPath) ? 1 : 0);
    return 1;
}
int H_LoadSettingsTable(lua_State* L) { // hela.load_settings_table() -> table
    lua_newtable(L);
    auto data = ReadSaveDataMap(SettingsConfigPath());
    for (const auto& [k, v] : data) {
        lua_pushstring(L, v.c_str());
        lua_setfield(L, -2, k.c_str());
    }
    return 1;
}

int H_SetSaveSlot(lua_State* L) {
    int slot = static_cast<int>(luaL_checkinteger(L, 1));
    ScriptEngine::SetSaveSlot(slot);
    return 0;
}

int H_GetSaveSlot(lua_State* L) {
    lua_pushinteger(L, ScriptEngine::GetSaveSlot());
    return 1;
}

int H_SaveGame(lua_State* L) {
    int slot = -1;
    if (lua_gettop(L) >= 1 && !lua_isnil(L, 1)) {
        slot = static_cast<int>(luaL_checkinteger(L, 1));
    }
    bool ok = ScriptEngine::SaveGameState(slot);
    lua_pushboolean(L, ok);
    return 1;
}

int H_SaveCheckpoint(lua_State* L) {
    bool ok = ScriptEngine::SaveCheckpoint(
        g_Engine ? g_Engine->GetScene() : nullptr,
        g_Engine ? g_Engine->GetQuestManager() : nullptr,
        g_Engine ? g_Engine->GetDialogueManager() : nullptr);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int H_LoadCheckpoint(lua_State* L) {
    bool ok = ScriptEngine::LoadCheckpoint(
        g_Engine ? g_Engine->GetScene() : nullptr,
        g_Engine ? g_Engine->GetQuestManager() : nullptr,
        g_Engine ? g_Engine->GetDialogueManager() : nullptr);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

static SurvivalSystem* ResolveSurvivalForLua() {
    if (Engine::HasInstance() && Engine::Get().GetGameplayManager()) {
        return Engine::Get().GetGameplayManager()->GetSurvivalSystem();
    }
    if (Engine::HasInstance() && Engine::Get().GetRenderer()) {
        return Engine::Get().GetRenderer()->GetSurvivalSystem();
    }
    return nullptr;
}

int H_SurvivalAliveCount(lua_State* L) {
    SurvivalSystem* s = ResolveSurvivalForLua();
    lua_pushinteger(L, s ? s->GetAliveInfectedCount() : 0);
    return 1;
}

int H_SurvivalIsCrouching(lua_State* L) {
    SurvivalSystem* s = ResolveSurvivalForLua();
    lua_pushboolean(L, (s && s->IsCrouching()) ? 1 : 0);
    return 1;
}

int H_SurvivalIsInCover(lua_State* L) {
    SurvivalSystem* s = ResolveSurvivalForLua();
    lua_pushboolean(L, (s && s->IsInCover()) ? 1 : 0);
    return 1;
}

int H_SurvivalSetCrouch(lua_State* L) {
    bool crouch = (lua_toboolean(L, 1) != 0);
    SurvivalSystem* s = ResolveSurvivalForLua();
    if (s && s->IsCrouching() != crouch && g_Engine && g_Engine->GetCamera()) {
        s->ToggleCrouch(*g_Engine->GetCamera());
    }
    return 0;
}

int H_SurvivalGiveItem(lua_State* L) { // hela.survival_give_item(kind, count) -> bool
    std::string kind = luaL_checkstring(L, 1);
    int count = static_cast<int>(luaL_optinteger(L, 2, 1));
    SurvivalSystem* s = ResolveSurvivalForLua();
    if (!s || count == 0) { lua_pushboolean(L, 0); return 1; }
    for (char& c : kind) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    auto& inv = s->GetInventoryMutable();
    bool matched = true;
    if (kind == "revolver" || kind == "pistol" || kind == "ammo") inv.RevolverAmmo = std::max(0, inv.RevolverAmmo + count);
    else if (kind == "shotgun") inv.ShotgunAmmo = std::max(0, inv.ShotgunAmmo + count);
    else if (kind == "rifle") inv.HuntingRifleAmmo = std::max(0, inv.HuntingRifleAmmo + count);
    else if (kind == "medkit" || kind == "healthkit") inv.HealthKits = std::clamp(inv.HealthKits + count, 0, 5);
    else if (kind == "shiv") inv.Shivs = std::clamp(inv.Shivs + count, 0, 5);
    else if (kind == "molotov") inv.Molotovs = std::clamp(inv.Molotovs + count, 0, 5);
    else if (kind == "nailbomb") inv.NailBombs = std::clamp(inv.NailBombs + count, 0, 5);
    else if (kind == "rag" || kind == "rags") inv.Rags = std::clamp(inv.Rags + count, 0, 6);
    else if (kind == "alcohol") inv.Alcohol = std::clamp(inv.Alcohol + count, 0, 6);
    else if (kind == "blade" || kind == "blades") inv.Blades = std::clamp(inv.Blades + count, 0, 6);
    else if (kind == "binding" || kind == "bindings") inv.Bindings = std::clamp(inv.Bindings + count, 0, 6);
    else if (kind == "explosive" || kind == "explosives") inv.Explosives = std::clamp(inv.Explosives + count, 0, 6);
    else if (kind == "sugar") inv.Sugar = std::clamp(inv.Sugar + count, 0, 6);
    else matched = false;
    lua_pushboolean(L, matched ? 1 : 0);
    return 1;
}

int H_SurvivalAlertAt(lua_State* L) { // hela.survival_alert_at(x, y, z, radius)
    float x = static_cast<float>(luaL_checknumber(L, 1));
    float y = static_cast<float>(luaL_checknumber(L, 2));
    float z = static_cast<float>(luaL_checknumber(L, 3));
    float radius = static_cast<float>(luaL_optnumber(L, 4, 25.0));
    SurvivalSystem* s = ResolveSurvivalForLua();
    if (s) {
        Vec3 soundPos{x, y, z};
        for (auto& inf : s->GetInfectedMutable()) {
            if (!inf.Alive) continue;
            if ((inf.Position - soundPos).Length() <= radius && inf.State != InfectedAIState::SprintChasing) {
                inf.LastSoundPos = soundPos;
                inf.MoveTarget = soundPos;
                inf.SoundInvestigateTimer = 7.0f;
                inf.State = InfectedAIState::InvestigatingSound;
            }
        }
    }
    return 0;
}

int H_LoadGame(lua_State* L) {
    int slot = -1;
    if (lua_gettop(L) >= 1 && !lua_isnil(L, 1)) {
        slot = static_cast<int>(luaL_checkinteger(L, 1));
    }
    bool ok = ScriptEngine::LoadGameState(slot);
    lua_pushboolean(L, ok);
    return 1;
}

int H_IsActionPressed(lua_State* L) {
    const char* act = luaL_checkstring(L, 1);
    lua_pushboolean(L, Input::IsActionPressed(act) ? 1 : 0);
    return 1;
}

int H_IsActionJustPressed(lua_State* L) {
    const char* act = luaL_checkstring(L, 1);
    lua_pushboolean(L, Input::IsActionJustPressed(act) ? 1 : 0);
    return 1;
}

int H_GetAxis(lua_State* L) {
    const char* axis = luaL_checkstring(L, 1);
    lua_pushnumber(L, Input::GetAxis(axis));
    return 1;
}

int H_PlayCutscene(lua_State* L) { // hela.play_cutscene(pathOrBuiltin [, isMidGame]) -> bool
    const std::string pathOrName = luaL_checkstring(L, 1);
    bool isMidGame = true;
    if (lua_gettop(L) >= 2 && lua_isboolean(L, 2)) {
        isMidGame = (lua_toboolean(L, 2) != 0);
    }
    if (!g_Engine || !g_Engine->GetCinematicSequencer() || !g_Engine->GetCamera() || !g_Engine->GetScene()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    Renderer3D* renderer = Engine::HasInstance() ? Engine::Get().GetRenderer() : nullptr;
    if (!renderer) {
        lua_pushboolean(L, 0);
        return 1;
    }
    auto mode = isMidGame ? CutscenePlaybackMode::MidGameCutscene : CutscenePlaybackMode::IntroStory;
    bool ok = g_Engine->GetCinematicSequencer()->StartPlayCutscene(
        pathOrName, *g_Engine->GetCamera(), *renderer, *g_Engine->GetScene(), mode);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int H_StopCutscene(lua_State* L) {
    if (g_Engine && g_Engine->GetCinematicSequencer() && g_Engine->GetCamera()) {
        g_Engine->GetCinematicSequencer()->StopCutscene(
            *g_Engine->GetCamera(), g_Engine->GetScene(), false);
    }
    return 0;
}

int H_IsCutscenePlaying(lua_State* L) {
    bool playing = (g_Engine && g_Engine->GetCinematicSequencer() && g_Engine->GetCinematicSequencer()->IsActive());
    lua_pushboolean(L, playing ? 1 : 0);
    return 1;
}

int H_GetCutsceneProgress(lua_State* L) {
    float prog = (g_Engine && g_Engine->GetCinematicSequencer()) ? g_Engine->GetCinematicSequencer()->GetSequenceProgress() : 0.0f;
    lua_pushnumber(L, prog);
    return 1;
}

int H_PlayMontage(lua_State* L) {
    const std::string clipName = luaL_checkstring(L, 1);
    float blendIn = (lua_gettop(L) >= 2 && !lua_isnil(L, 2)) ? static_cast<float>(lua_tonumber(L, 2)) : 0.1f;
    float blendOut = (lua_gettop(L) >= 3 && !lua_isnil(L, 3)) ? static_cast<float>(lua_tonumber(L, 3)) : 0.15f;
    float playRate = (lua_gettop(L) >= 4 && !lua_isnil(L, 4)) ? static_cast<float>(lua_tonumber(L, 4)) : 1.0f;

    if (!g_Engine || !g_Engine->GetAnimationController()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    g_Engine->GetAnimationController()->PlayMontage(clipName, blendIn, blendOut, playRate);
    lua_pushboolean(L, 1);
    return 1;
}

int H_StopMontage(lua_State* L) {
    float blendOut = (lua_gettop(L) >= 1 && !lua_isnil(L, 1)) ? static_cast<float>(lua_tonumber(L, 1)) : 0.15f;
    if (g_Engine && g_Engine->GetAnimationController()) {
        g_Engine->GetAnimationController()->StopMontage(blendOut);
    }
    return 0;
}

int H_IsPlayingMontage(lua_State* L) {
    bool playing = (g_Engine && g_Engine->GetAnimationController() && g_Engine->GetAnimationController()->IsPlayingMontage());
    lua_pushboolean(L, playing ? 1 : 0);
    return 1;
}

int H_GetActiveMontage(lua_State* L) {
    if (g_Engine && g_Engine->GetAnimationController()) {
        lua_pushstring(L, g_Engine->GetAnimationController()->GetActiveMontageName().c_str());
    } else {
        lua_pushstring(L, "");
    }
    return 1;
}

// ---- Data-driven Dialogue System Bindings (.hela_dlg) -----------------------
int H_StartDialogue(lua_State* L) { // hela.start_dialogue(path_or_id [, startNode]) -> bool
    if (!g_Engine || !g_Engine->GetDialogueManager()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const std::string path = luaL_checkstring(L, 1);
    const std::string startNode = (lua_gettop(L) >= 2 && !lua_isnil(L, 2)) ? luaL_checkstring(L, 2) : "";
    bool ok = g_Engine->GetDialogueManager()->StartDialogue(path, startNode);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int H_StopDialogue(lua_State* L) { // hela.stop_dialogue()
    if (g_Engine && g_Engine->GetDialogueManager()) {
        g_Engine->GetDialogueManager()->StopDialogue();
    }
    return 0;
}

int H_IsDialogueActive(lua_State* L) { // hela.is_dialogue_active() -> bool
    bool active = g_Engine && g_Engine->GetDialogueManager() && g_Engine->GetDialogueManager()->IsActive();
    lua_pushboolean(L, active ? 1 : 0);
    return 1;
}

int H_GetDialogueSpeaker(lua_State* L) { // hela.get_dialogue_speaker() -> string
    if (g_Engine && g_Engine->GetDialogueManager() && g_Engine->GetDialogueManager()->IsActive()) {
        lua_pushstring(L, g_Engine->GetDialogueManager()->GetCurrentSpeaker().c_str());
    } else {
        lua_pushstring(L, "");
    }
    return 1;
}

int H_GetDialogueText(lua_State* L) { // hela.get_dialogue_text() -> string
    if (g_Engine && g_Engine->GetDialogueManager() && g_Engine->GetDialogueManager()->IsActive()) {
        lua_pushstring(L, g_Engine->GetDialogueManager()->GetCurrentText().c_str());
    } else {
        lua_pushstring(L, "");
    }
    return 1;
}

int H_GetDialogueChoices(lua_State* L) { // hela.get_dialogue_choices() -> table of strings
    lua_newtable(L);
    if (!g_Engine || !g_Engine->GetDialogueManager() || !g_Engine->GetDialogueManager()->IsActive()) {
        return 1;
    }
    auto choices = g_Engine->GetDialogueManager()->GetAvailableChoices(g_Engine->GetQuestManager());
    for (size_t i = 0; i < choices.size(); ++i) {
        lua_pushstring(L, choices[i].Text.c_str());
        lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
    }
    return 1;
}

int H_SelectDialogueChoice(lua_State* L) { // hela.select_dialogue_choice(index) -> bool (1-based index)
    if (!g_Engine || !g_Engine->GetDialogueManager() || !g_Engine->GetDialogueManager()->IsActive()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    int idx = static_cast<int>(luaL_checkinteger(L, 1));
    if (idx < 1) {
        lua_pushboolean(L, 0);
        return 1;
    }
    bool ok = g_Engine->GetDialogueManager()->SelectChoice(static_cast<size_t>(idx - 1), g_Engine->GetQuestManager());
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int H_AdvanceDialogue(lua_State* L) { // hela.advance_dialogue() -> bool
    if (!g_Engine || !g_Engine->GetDialogueManager() || !g_Engine->GetDialogueManager()->IsActive()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    bool ok = g_Engine->GetDialogueManager()->Advance(g_Engine->GetQuestManager());
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

// ---- Data-driven Quest System Bindings (.hela_quest) -------------------------
int H_LoadQuest(lua_State* L) { // hela.load_quest(filepath) -> bool
    if (!g_Engine || !g_Engine->GetQuestManager()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const std::string path = luaL_checkstring(L, 1);
    bool ok = g_Engine->GetQuestManager()->LoadQuest(path);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int H_StartQuest(lua_State* L) { // hela.start_quest(quest_id) -> bool
    if (!g_Engine || !g_Engine->GetQuestManager()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const std::string qid = luaL_checkstring(L, 1);
    bool ok = g_Engine->GetQuestManager()->StartQuest(qid);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int H_AdvanceQuest(lua_State* L) { // hela.advance_quest(quest_id, objective_id [, amount]) -> bool
    if (!g_Engine || !g_Engine->GetQuestManager()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const std::string qid = luaL_checkstring(L, 1);
    const std::string oid = luaL_checkstring(L, 2);
    int amt = (lua_gettop(L) >= 3 && !lua_isnil(L, 3)) ? static_cast<int>(lua_tointeger(L, 3)) : 1;
    bool ok = g_Engine->GetQuestManager()->AdvanceObjective(qid, oid, amt);
    if (ok) {
        ScriptEngine::SaveGameState(ScriptEngine::GetSaveSlot());
    }
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int H_CompleteQuest(lua_State* L) { // hela.complete_quest(quest_id) -> bool
    if (!g_Engine || !g_Engine->GetQuestManager()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const std::string qid = luaL_checkstring(L, 1);
    bool ok = g_Engine->GetQuestManager()->CompleteQuest(qid);
    if (ok) {
        ScriptEngine::SaveGameState(ScriptEngine::GetSaveSlot());
    }
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int H_FailQuest(lua_State* L) { // hela.fail_quest(quest_id) -> bool
    if (!g_Engine || !g_Engine->GetQuestManager()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const std::string qid = luaL_checkstring(L, 1);
    bool ok = g_Engine->GetQuestManager()->FailQuest(qid);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

int H_GetQuestStatus(lua_State* L) { // hela.get_quest_status(quest_id) -> string ("not_started"|"active"|"completed"|"failed")
    if (!g_Engine || !g_Engine->GetQuestManager()) {
        lua_pushstring(L, "not_started");
        return 1;
    }
    const std::string qid = luaL_checkstring(L, 1);
    QuestState st = g_Engine->GetQuestManager()->GetQuestState(qid);
    switch (st) {
        case QuestState::Active: lua_pushstring(L, "active"); break;
        case QuestState::Completed: lua_pushstring(L, "completed"); break;
        case QuestState::Failed: lua_pushstring(L, "failed"); break;
        default: lua_pushstring(L, "not_started"); break;
    }
    return 1;
}

int H_IsQuestActive(lua_State* L) { // hela.is_quest_active(quest_id) -> bool
    if (!g_Engine || !g_Engine->GetQuestManager()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const std::string qid = luaL_checkstring(L, 1);
    lua_pushboolean(L, g_Engine->GetQuestManager()->IsQuestActive(qid) ? 1 : 0);
    return 1;
}

int H_IsQuestCompleted(lua_State* L) { // hela.is_quest_completed(quest_id) -> bool
    if (!g_Engine || !g_Engine->GetQuestManager()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const std::string qid = luaL_checkstring(L, 1);
    lua_pushboolean(L, g_Engine->GetQuestManager()->IsQuestCompleted(qid) ? 1 : 0);
    return 1;
}

// ---- Localization (i18n) Bindings (.hela_lang) ------------------------------
int H_Translate(lua_State* L) { // hela.tr(key [, fallback]) -> string
    const std::string key = luaL_checkstring(L, 1);
    const std::string fallback = (lua_gettop(L) >= 2 && !lua_isnil(L, 2)) ? luaL_checkstring(L, 2) : "";
    std::string result = Localization::Get().Translate(key, fallback);
    lua_pushstring(L, result.c_str());
    return 1;
}

int H_SetLanguage(lua_State* L) { // hela.set_language(code)
    const std::string code = luaL_checkstring(L, 1);
    Localization::Get().SetLanguage(code);
    return 0;
}

int H_GetLanguage(lua_State* L) { // hela.get_language() -> string
    lua_pushstring(L, Localization::Get().GetLanguage().c_str());
    return 1;
}

int H_ReloadShaders(lua_State* L) { // hela.reload_shaders() -> bool
    Renderer3D* renderer = Engine::HasInstance() ? Engine::Get().GetRenderer() : nullptr;
    if (!renderer) {
        lua_pushboolean(L, 0);
        return 1;
    }
    bool ok = renderer->ReloadShaders();
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}



const luaL_Reg kEntityMethods[] = {
    {"get_position", E_GetPosition}, {"set_position", E_SetPosition},
    {"get_rotation", E_GetRotation}, {"set_rotation", E_SetRotation},
    {"get_scale", E_GetScale},       {"set_scale", E_SetScale},
    {"translate", E_Translate},      {"rotate", E_Rotate},
    {"get_name", E_GetName},         {"set_name", E_SetName},
    {"is_valid", E_IsValid},         {"is_active", E_IsActive}, {"set_active", E_SetActive},
    {"set_emissive", E_SetEmissive}, {"set_light", E_SetLight}, {"set_spotlight", E_SetSpotlight}, {"set_post_process", E_SetPostProcess}, {"destroy", E_Destroy},
    {"get_health", E_GetHealth},     {"set_health", E_SetHealth},
    {"get_max_health", E_GetMaxHealth}, {"set_max_health", E_SetMaxHealth},
    {"damage", E_Damage},
    {"set_prompt", E_SetPrompt},     {"get_prompt", E_GetPrompt},
    {"is_lit", E_IsLit},             {"set_lit", E_SetLit},
    {"set_parent", E_SetParent},     {"get_parent", E_GetParent},
    {"get_world_position", E_GetWorldPosition},
    {"get_children", E_GetChildren},
    {"set_texture", E_SetTexture},   {"get_texture", E_GetTexture},
    {"set_model", E_SetModel},       {"get_model", E_GetModel},
    {"set_collider", E_SetCollider}, {"set_collider_enabled", E_SetColliderEnabled}, {"is_trigger", E_IsTrigger},
    {"set_script", E_SetScript},     {"get_script", E_GetScript},
    {"look_at", E_LookAt},           {"distance_to", E_DistanceTo},
    {"set_material", E_SetMaterial}, {"get_material", E_GetMaterial},
    {"set_velocity", E_SetVelocity}, {"get_velocity", E_GetVelocity},
    {"apply_impulse", E_ApplyImpulse}, {"apply_force", E_ApplyForce}, {"set_gravity_scale", E_SetGravityScale},
    {"set_vehicle_input", E_SetVehicleInput}, {"get_vehicle_speed", E_GetVehicleSpeed},
    {"get_tag", E_GetTag},           {"set_tag", E_SetTag},         {"has_tag", E_HasTag},
    {"move_to", E_MoveTo},           {"stop_movement", E_StopMovement},
    {"play_animation", E_PlayAnimation}, {"attach_socket", E_AttachSocket},
    {"play_sound", E_PlaySound}, {"play_audio", E_PlayAudio}, {"stop_audio", E_StopAudio},
    {nullptr, nullptr}
};

const luaL_Reg kHelaFunctions[] = {
    {"log", H_Log}, {"time", H_Time}, {"key_down", H_KeyDown}, {"mouse_down", H_MouseDown},
    {"is_action_pressed", H_IsActionPressed}, {"is_action_just_pressed", H_IsActionJustPressed},
    {"get_axis", H_GetAxis},
    {"bind_action", H_BindAction}, {"mouse_delta", H_MouseDelta}, {"mouse_scroll", H_MouseScroll},
    {"is_input_down", H_IsInputDown}, {"input_display_name", H_InputDisplayName}, {"poll_any_input", H_PollAnyInput},
    {"set_engine_binding", H_SetEngineBinding}, {"get_engine_binding", H_GetEngineBinding},
    {"is_gamepad_connected", H_IsGamepadConnected}, {"gamepad_axis", H_GamepadAxis}, {"gamepad_button", H_GamepadButton},
    {"set_default_controls", H_SetDefaultControls}, {"get_default_controls", H_GetDefaultControls},
    {"find", H_Find}, {"find_by_tag", H_FindByTag},
    {"player_position", H_PlayerPosition}, {"set_player_position", H_SetPlayerPosition},
    {"push_player", H_PushPlayer}, {"player_velocity", H_PlayerVelocity}, {"player_grounded", H_PlayerGrounded},
    {"camera_forward", H_CameraForward}, {"camera_right", H_CameraRight}, {"camera_up", H_CameraUp},
    {"camera_position", H_CameraPosition}, {"camera_rotation", H_CameraRotation},
    {"set_camera_rotation", H_SetCameraRotation}, {"camera_look_at", H_CameraLookAt},
    {"terrain_height", H_TerrainHeight}, {"camera_shake", H_CameraShake},
    {"set_third_person", H_SetThirdPerson}, {"is_third_person", H_IsThirdPerson},
    {"set_aiming", H_SetAiming}, {"is_aiming", H_IsAiming}, {"get_aim_blend", H_GetAimBlend},
    {"swap_shoulder", H_SwapShoulder}, {"set_shoulder", H_SetShoulder}, {"get_shoulder", H_GetShoulder},
    {"apply_recoil", H_ApplyRecoil}, {"set_aim_fov_delta", H_SetAimFovDelta},
    {"character_right_hand", H_CharacterRightHand}, {"trigger_character_recoil", H_TriggerCharacterRecoil}, {"trigger_character_reload", H_TriggerCharacterReload},
    {"set_graphics", H_SetGraphics}, {"get_graphics", H_GetGraphics}, {"get_fps", H_GetFPS},
    {"load_scene", H_LoadScene}, {"current_scene", H_CurrentScene},
    {"notify", H_Notify}, {"set_objective", H_SetObjective}, {"spawn", H_Spawn}, {"clone", H_Clone},
    {"set_weapons_enabled", H_SetWeaponsEnabled}, {"weapons_enabled", H_WeaponsEnabled},
    {"set_player_profile", H_SetPlayerProfile}, {"get_player_profile", H_GetPlayerProfile},
    {"set_player_model", H_SetPlayerModel}, {"set_player_speed", H_SetPlayerSpeed},
    {"equip_weapon", H_EquipWeapon}, {"get_equipped_weapon", H_GetEquippedWeapon},
    {"raycast", H_Raycast},
    {"ui_text", H_UIText}, {"ui_bar", H_UIBar}, {"ui_panel", H_UIPanel}, {"ui_banner", H_UIBanner}, {"ui_button", H_UIButton}, {"ui_image", H_UIImage},
    {"ui_rect", H_UIRect}, {"ui_vignette", H_UIVignette}, {"ui_line", H_UILine},
    {"ui_circle", H_UICircle}, {"ui_arc", H_UIArc}, {"ui_grad_rect", H_UIGradRect},
    {"ui_slider", H_UISlider}, {"ui_button_ex", H_UIButtonEx}, {"ui_button_clicked", H_UIButtonClicked}, {"mouse_pos_norm", H_MousePosNorm},
    {"set_hud_theme", H_SetHUDTheme}, {"set_hud_visibility", H_SetHUDVisibility}, {"set_capture_tab", H_SetCaptureTab}, {"set_capture_esc", H_SetCaptureEsc},
    {"set_input_frozen", H_SetInputFrozen}, {"set_cutscene_camera", H_SetCutsceneCamera},
    {"set_crouch", H_SetCrouch}, {"is_crouching", H_IsCrouching}, {"request_stop_play", H_RequestStopPlay}, {"quit", H_Quit},
    {"save_setting", H_SaveSetting}, {"load_setting", H_LoadSetting},
    {"save_settings_table", H_SaveSettingsTable}, {"load_settings_table", H_LoadSettingsTable},
    {"canvas_load", H_CanvasLoad}, {"canvas_clear", H_CanvasClear}, {"canvas_set_enabled", H_CanvasSetEnabled}, {"canvas_is_enabled", H_CanvasIsEnabled},
    {"canvas_set_progress", H_CanvasSetProgress}, {"canvas_set_text", H_CanvasSetText}, {"canvas_set_input_text", H_CanvasSetInputText},
    {"canvas_set_visible", H_CanvasSetVisible}, {"canvas_set_color", H_CanvasSetColor}, {"canvas_set_texture", H_CanvasSetTexture},
    {"canvas_get_value", H_CanvasGetValue}, {"canvas_get_toggle", H_CanvasGetToggle}, {"canvas_get_text", H_CanvasGetText},
    {"canvas_notify", H_CanvasNotify},
    {"set_cursor_visible", H_SetCursorVisible}, {"is_cursor_visible", H_IsCursorVisible},
    {"spawn_sparks", H_SpawnSparks}, {"spawn_shockwave", H_SpawnShockwave}, {"spawn_explosion", H_SpawnExplosion}, {"spawn_tracer", H_SpawnTracer},
    {"set_time_of_day", H_SetTimeOfDay}, {"get_time_of_day", H_GetTimeOfDay}, {"set_time_cycle", H_SetTimeCycle},
    {"set_fog", H_SetFog}, {"get_fog", H_GetFog}, {"set_fog_tint", H_SetFogTint},
    {"set_weather", H_SetWeather}, {"trigger_lightning", H_TriggerLightning},
    {"set_sun_intensity", H_SetSunIntensity}, {"get_sun_intensity", H_GetSunIntensity},
    {"generate_biome", H_GenerateBiome}, {"generate_wfc", H_GenerateWfc},
    {"play_sound", H_PlaySound}, {"play_music", H_PlayMusic}, {"stop_music", H_StopMusic},
    {"play_dialogue", H_PlayDialogue},
    {"set_audio_bus_volume", H_SetAudioBusVolume}, {"get_audio_bus_volume", H_GetAudioBusVolume},
    {"trigger_audio_ducking", H_TriggerAudioDucking},
    {"play_cutscene", H_PlayCutscene}, {"stop_cutscene", H_StopCutscene},
    {"is_cutscene_playing", H_IsCutscenePlaying}, {"get_cutscene_progress", H_GetCutsceneProgress},
    {"play_montage", H_PlayMontage}, {"stop_montage", H_StopMontage},
    {"is_playing_montage", H_IsPlayingMontage}, {"get_active_montage", H_GetActiveMontage},
    {"instantiate_prefab", H_InstantiatePrefab}, {"save_prefab", H_SavePrefab},
    {"start_dialogue", H_StartDialogue}, {"stop_dialogue", H_StopDialogue},
    {"is_dialogue_active", H_IsDialogueActive}, {"get_dialogue_speaker", H_GetDialogueSpeaker},
    {"get_dialogue_text", H_GetDialogueText}, {"get_dialogue_choices", H_GetDialogueChoices},
    {"select_dialogue_choice", H_SelectDialogueChoice}, {"advance_dialogue", H_AdvanceDialogue},
    {"load_quest", H_LoadQuest}, {"start_quest", H_StartQuest},
    {"advance_quest", H_AdvanceQuest}, {"complete_quest", H_CompleteQuest},
    {"fail_quest", H_FailQuest}, {"get_quest_status", H_GetQuestStatus},
    {"is_quest_active", H_IsQuestActive}, {"is_quest_completed", H_IsQuestCompleted},
    {"tr", H_Translate}, {"localize", H_Translate},
    {"set_language", H_SetLanguage}, {"get_language", H_GetLanguage},
    {"reload_shaders", H_ReloadShaders},
    {"save_game", H_SaveGame}, {"load_game", H_LoadGame},
    {"save_checkpoint", H_SaveCheckpoint}, {"load_checkpoint", H_LoadCheckpoint},
    {"save_data", H_SaveData}, {"load_data", H_LoadData}, {"clear_save_data", H_ClearSaveData},
    {"set_save_slot", H_SetSaveSlot}, {"get_save_slot", H_GetSaveSlot},
    {"set_global", H_SetGlobal}, {"get_global", H_GetGlobal},
    {"survival_alive_count", H_SurvivalAliveCount},
    {"survival_is_crouching", H_SurvivalIsCrouching},
    {"survival_is_in_cover", H_SurvivalIsInCover},
    {"survival_set_crouch", H_SurvivalSetCrouch},
    {"survival_give_item", H_SurvivalGiveItem},
    {"survival_alert_at", H_SurvivalAlertAt},
    {nullptr, nullptr}
};

} // namespace

ScriptEngine::ScriptEngine() = default;
ScriptEngine::~ScriptEngine() { Stop(); }

void ScriptEngine::SetInputCallbacks(KeyQuery key, MouseQuery mouse) {
    m_Key = std::move(key);
    m_Mouse = std::move(mouse);
}

void ScriptEngine::Log(const std::string& msg) {
    std::ostream& out = Logger::IsRedirectedToStdErr() ? std::cerr : std::cout;
    out << "[LUA] " << msg << std::endl;
    const bool isErr = (msg.find("ERROR") != std::string::npos || msg.find("error") != std::string::npos ||
                        (msg.find("failed") != std::string::npos && msg.find("0 failed") == std::string::npos));
    Logger::RecordQuiet(isErr ? LogLevel::Error : LogLevel::Info, "[LUA] " + msg);
    if (m_LogCallback) m_LogCallback(msg);
}

void ScriptEngine::SetSaveSlot(int slot) {
    if (slot < 1) slot = 1;
    if (slot > 9) slot = 9;
    g_ActiveSaveSlot = slot;
}

int ScriptEngine::GetSaveSlot() {
    return g_ActiveSaveSlot;
}

bool ScriptEngine::SaveGameState(int slot, Scene* scene, QuestManager* quests, DialogueManager* dialogue, SurvivalSystem* survival) {
    if (slot > 0) SetSaveSlot(slot);
    const int targetSlot = (slot >= 0) ? slot : g_ActiveSaveSlot;
    if (!scene && g_Engine) scene = g_Engine->GetScene();
    if (!quests && g_Engine) {
        quests = g_Engine->GetQuestManager();
    }
    if (!dialogue && g_Engine) {
        dialogue = g_Engine->GetDialogueManager();
    }
    SurvivalSystem* surv = survival;
    CombatSystem* combat = nullptr;
    Camera3D* cam = (g_Engine && g_Engine->GetCamera()) ? g_Engine->GetCamera() : (Engine::HasInstance() ? &Engine::Get().GetCamera() : nullptr);
    if (!surv && Engine::HasInstance() && Engine::Get().GetGameplayManager()) {
        surv = Engine::Get().GetGameplayManager()->GetSurvivalSystem();
    }
    if (Engine::HasInstance() && Engine::Get().GetGameplayManager()) {
        combat = Engine::Get().GetGameplayManager()->GetCombatSystem();
    }

    std::string scenePath = scene ? scene->GetCurrentScenePath() : (g_Engine && g_Engine->GetScene() ? g_Engine->GetScene()->GetCurrentScenePath() : "");
    std::string targetPath = MakeSavePath(scenePath, targetSlot);

    auto data = ReadSaveDataMap(targetPath);

    // Purge stale custom flags, blackboard entries, and previous survival enemy list
    for (auto it = data.begin(); it != data.end(); ) {
        if (it->first.rfind("__flag_", 0) == 0 || it->first.rfind("__lua_bb_", 0) == 0 || it->first.rfind("__surv_", 0) == 0) {
            it = data.erase(it);
        } else {
            ++it;
        }
    }

    // 1. Timestamp & Metadata
    auto now = std::chrono::system_clock::now();
    std::time_t now_c = std::chrono::system_clock::to_time_t(now);
    char timeBuf[64];
    std::strftime(timeBuf, sizeof(timeBuf), "%Y-%m-%d %H:%M", std::localtime(&now_c));
    data["__meta_timestamp"] = timeBuf;
    data["__meta_save_version"] = "2.0";
    data["__meta_engine_version"] = "0.4.0";

    if (cam) {
        data["__cam_yaw"] = std::to_string(cam->GetYaw());
        data["__cam_pitch"] = std::to_string(cam->GetPitch());
    }

    // 2. Player Entity State & Scene Blackboard Flags
    if (scene) {
        data["__meta_scene"] = scene->GetCurrentScenePath();
        data["__scene_objective"] = scene->GetObjective();
        for (const auto& [fk, fv] : scene->GetCustomFlags()) {
            data["__flag_" + fk] = fv ? "1" : "0";
        }
        for (const auto& ent : scene->GetEntities()) {
            if (IsPlayerEntity(ent)) {
                Vec3 pos = scene->GetWorldPosition(ent.ID);
                Vec3 rot = ent.Transform.Rotation;
                data["__player_pos"] = std::to_string(pos.x) + " " + std::to_string(pos.y) + " " + std::to_string(pos.z);
                data["__player_rot"] = std::to_string(rot.x) + " " + std::to_string(rot.y) + " " + std::to_string(rot.z);
                int curHp = static_cast<int>(std::round(ent.Health));
                int maxHp = static_cast<int>(std::round(ent.MaxHealth));
                data["__player_health"] = std::to_string(curHp) + " " + std::to_string(maxHp);

                if (ent.HasInventory) {
                    // Purge previous stale inventory keys so dropped or consumed items are not resurrected
                    for (size_t s = 0; s < InventoryComponent::MAX_SLOTS; ++s) {
                        data.erase("__inv_slot_" + std::to_string(s));
                    }
                    for (size_t s = 0; s < InventoryComponent::MAX_SLOTS; ++s) {
                        const auto& item = ent.Inventory.Slots[s];
                        if (item.Count > 0 && !item.ID.empty()) {
                            data["__inv_slot_" + std::to_string(s)] = item.ID + ":" + std::to_string(item.Count);
                        }
                    }
                }
                break;
            }
        }
    }

    // 3. Lua In-Memory Blackboard
    for (const auto& [bk, bv] : g_Blackboard) {
        data["__lua_bb_" + bk] = std::to_string(bv);
    }

    // 4. Survival System State (inventory, infected, pickups, Echo)
    if (surv && surv->IsInitialized()) {
        surv->ExportSaveState(data, combat);
    }

    // 5. Quest States
    if (quests) {
        for (const auto* q : quests->GetAllQuests()) {
            if (!q) continue;
            data["__quest_" + q->Id + "_state"] = std::to_string(static_cast<int>(q->State));
            for (const auto& obj : q->Objectives) {
                data["__quest_" + q->Id + "_" + obj.Id + "_cnt"] = std::to_string(obj.CurrentCount);
                data["__quest_" + q->Id + "_" + obj.Id + "_done"] = obj.IsCompleted ? "1" : "0";
            }
        }
    }

    // 6. Active Dialogue State
    if (dialogue && dialogue->IsActive()) {
        data["__dlg_active"] = "1";
        data["__dlg_file"] = dialogue->GetCurrentFilePath();
        data["__dlg_node"] = dialogue->GetCurrentNodeId();
    } else {
        data["__dlg_active"] = "0";
    }

    return WriteSaveDataMap(data, targetPath);
}

bool ScriptEngine::LoadGameState(int slot, Scene* scene, QuestManager* quests, DialogueManager* dialogue, SurvivalSystem* survival) {
    if (slot > 0) SetSaveSlot(slot);
    const int targetSlot = (slot >= 0) ? slot : g_ActiveSaveSlot;
    if (!scene && g_Engine) scene = g_Engine->GetScene();
    if (!quests && g_Engine) {
        quests = g_Engine->GetQuestManager();
    }
    if (!dialogue && g_Engine) {
        dialogue = g_Engine->GetDialogueManager();
    }
    SurvivalSystem* surv = survival;
    CombatSystem* combat = nullptr;
    Camera3D* cam = (g_Engine && g_Engine->GetCamera()) ? g_Engine->GetCamera() : (Engine::HasInstance() ? &Engine::Get().GetCamera() : nullptr);
    if (!surv && Engine::HasInstance() && Engine::Get().GetGameplayManager()) {
        surv = Engine::Get().GetGameplayManager()->GetSurvivalSystem();
    }
    if (Engine::HasInstance() && Engine::Get().GetGameplayManager()) {
        combat = Engine::Get().GetGameplayManager()->GetCombatSystem();
    }

    std::string scenePath = scene ? scene->GetCurrentScenePath() : (g_Engine && g_Engine->GetScene() ? g_Engine->GetScene()->GetCurrentScenePath() : "");
    std::string targetPath = MakeSavePath(scenePath, targetSlot);

    auto data = ReadSaveDataMap(targetPath);
    if (data.empty()) {
        if (targetSlot == 1) {
            std::string stem = scenePath.empty() ? "sandbox" : std::filesystem::path(scenePath).stem().string();
            data = ReadSaveDataMap(GetReadableDataPath("saves/" + stem + "_slot1.dat"));
            if (data.empty()) data = ReadSaveDataMap(GetReadableDataPath("saves/" + stem + ".dat"));
        }
        if (data.empty()) return false;
    }

    // Check if the saved state belongs to a different scene
    auto itMetaScene = data.find("__meta_scene");
    if (itMetaScene != data.end() && !itMetaScene->second.empty() && scene) {
        std::string savedScene = itMetaScene->second;
        if (savedScene != scene->GetCurrentScenePath() && std::filesystem::exists(savedScene)) {
            SceneSerializer::Load(savedScene, *scene);
        }
    }

    // Apply Player State
    if (scene) {
        for (auto& ent : scene->GetEntities()) {
            if (IsPlayerEntity(ent)) {
                auto itPos = data.find("__player_pos");
                if (itPos != data.end()) {
                    std::istringstream ss(itPos->second);
                    Vec3 pos;
                    if (ss >> pos.x >> pos.y >> pos.z) {
                        ent.Transform.Position = pos;
                    }
                }
                auto itRot = data.find("__player_rot");
                if (itRot != data.end()) {
                    std::istringstream ss(itRot->second);
                    Vec3 rot;
                    if (ss >> rot.x >> rot.y >> rot.z) {
                        ent.Transform.Rotation = rot;
                    }
                }
                auto itHp = data.find("__player_health");
                if (itHp != data.end()) {
                    std::istringstream ss(itHp->second);
                    float curHp, maxHp;
                    if (ss >> curHp >> maxHp) {
                        ent.Health = curHp;
                        ent.MaxHealth = maxHp;
                    }
                }
                if (ent.HasInventory) {
                    for (size_t s = 0; s < InventoryComponent::MAX_SLOTS; ++s) {
                        ent.Inventory.Slots[s] = InventoryItem{};
                    }
                    for (size_t s = 0; s < InventoryComponent::MAX_SLOTS; ++s) {
                        auto itSlot = data.find("__inv_slot_" + std::to_string(s));
                        if (itSlot != data.end()) {
                            auto colon = itSlot->second.find(':');
                            if (colon != std::string::npos) {
                                ent.Inventory.Slots[s].ID = itSlot->second.substr(0, colon);
                                try {
                                    ent.Inventory.Slots[s].Count = std::stoi(itSlot->second.substr(colon + 1));
                                } catch (...) {
                                    ent.Inventory.Slots[s].Count = 0;
                                }
                            }
                        }
                    }
                }
                break;
            }
        }
    }

    // Apply Quest States
    if (quests) {
        for (const auto& [k, v] : data) {
            if (k.rfind("__quest_", 0) == 0 && k.find("_state") != std::string::npos) {
                std::string qId = k.substr(8, k.length() - 8 - 6);
                int stateInt = 0;
                try { stateInt = std::stoi(v); } catch (...) { continue; }
                Quest* q = quests->GetQuest(qId);
                if (q) {
                    q->State = static_cast<QuestState>(stateInt);
                    for (auto& obj : q->Objectives) {
                        auto itCnt = data.find("__quest_" + qId + "_" + obj.Id + "_cnt");
                        if (itCnt != data.end()) {
                            try { obj.CurrentCount = std::stoi(itCnt->second); } catch (...) {}
                        }
                        auto itDone = data.find("__quest_" + qId + "_" + obj.Id + "_done");
                        if (itDone != data.end()) obj.IsCompleted = (itDone->second == "1");
                    }
                }
            }
        }
    }

    // Restore Dialogue State
    if (dialogue) {
        auto itDlgActive = data.find("__dlg_active");
        if (itDlgActive != data.end() && itDlgActive->second == "1") {
            auto itDlgFile = data.find("__dlg_file");
            auto itDlgNode = data.find("__dlg_node");
            if (itDlgFile != data.end() && !itDlgFile->second.empty()) {
                std::string node = (itDlgNode != data.end()) ? itDlgNode->second : "";
                dialogue->StartDialogue(itDlgFile->second, node);
            }
        }
    }

    // Restore Scene Flags & Objective
    if (scene) {
        scene->ClearCustomFlags();
        auto itObj = data.find("__scene_objective");
        if (itObj != data.end() && !itObj->second.empty()) {
            scene->SetObjective(itObj->second);
        }
        for (const auto& [k, v] : data) {
            if (k.rfind("__flag_", 0) == 0 && k.size() > 7) {
                scene->SetFlag(k.substr(7), v == "1");
            }
        }
    }

    // Restore Lua Blackboard
    g_Blackboard.clear();
    for (const auto& [k, v] : data) {
        if (k.rfind("__lua_bb_", 0) == 0 && k.size() > 9) {
            try {
                g_Blackboard[k.substr(9)] = std::stod(v);
            } catch (...) {}
        }
    }

    // Sync Camera & Physics Virtual Character Position + Orientation on Load
    if (cam) {
        auto itPos = data.find("__player_pos");
        if (itPos != data.end()) {
            std::istringstream ss(itPos->second);
            Vec3 pos;
            if (ss >> pos.x >> pos.y >> pos.z) {
                cam->SetPlayerFeetPosition(pos);
            }
        }
        auto itYaw = data.find("__cam_yaw");
        auto itPitch = data.find("__cam_pitch");
        if (itYaw != data.end() && itPitch != data.end()) {
            try {
                cam->SetRotation(std::stof(itYaw->second), std::stof(itPitch->second));
            } catch (...) {}
        }
    }

    // Restore Survival System State (inventory, infected, pickups, Echo)
    if (surv) {
        surv->ImportSaveState(data, cam, combat);
    }

    return true;
}

bool ScriptEngine::SaveCheckpoint(Scene* scene, QuestManager* quests, DialogueManager* dialogue, SurvivalSystem* survival) {
    return SaveGameState(0, scene, quests, dialogue, survival);
}

bool ScriptEngine::LoadCheckpoint(Scene* scene, QuestManager* quests, DialogueManager* dialogue, SurvivalSystem* survival) {
    return LoadGameState(0, scene, quests, dialogue, survival);
}

bool ScriptEngine::GetSlotMetadata(int slot, const std::string& scenePath, std::string& outTimestamp, std::string& outDetails) {
    std::string stem = std::filesystem::path(scenePath).stem().string();
    if (stem.empty()) stem = "sandbox";
    std::string path = MakeSavePath(scenePath, slot);
    std::map<std::string, std::string> data;
    if (!ReadSaveFile(path, data)) {
        if (slot == 1) {
            if (!ReadSaveFile(GetReadableDataPath("saves/" + stem + "_slot1.dat"), data) &&
                !ReadSaveFile(GetReadableDataPath("saves/" + stem + ".dat"), data)) return false;
        } else {
            return false;
        }
    }
    outTimestamp = data["__meta_timestamp"];
    std::string hp = data["__player_health"];
    if (!hp.empty()) {
        outDetails = "Health: " + hp.substr(0, hp.find(' '));
    }
    return true;
}

size_t ScriptEngine::GetFailedCount() const noexcept {
    return static_cast<size_t>(std::count_if(m_Instances.begin(), m_Instances.end(), [](const Instance& i) { return i.Failed; }));
}

void ScriptEngine::PushEntity(uint32_t id) { PushEntityTable(m_L, id); }

size_t ScriptEngine::Start(Scene* scene) {
    Stop();
    if (!scene) return 0;
    m_Scene = scene;
    m_SceneGeneration = scene->GetGeneration();
    m_Time = 0.0;

    m_L = luaL_newstate();
    if (!m_L) { Log("ERROR: could not create Lua state"); return 0; }
    g_Engine = this;
    g_Blackboard.clear();
    Localization::Get().ScanLocales("assets/locales");

    // Sandbox: only safe libraries (no io / os / package / debug).
    const luaL_Reg libs[] = {
        {LUA_GNAME, luaopen_base}, {LUA_TABLIBNAME, luaopen_table}, {LUA_STRLIBNAME, luaopen_string},
        {LUA_MATHLIBNAME, luaopen_math}, {LUA_UTF8LIBNAME, luaopen_utf8}, {nullptr, nullptr}
    };
    for (const luaL_Reg* lib = libs; lib->func; ++lib) {
        luaL_requiref(m_L, lib->name, lib->func, 1);
        lua_pop(m_L, 1);
    }
    for (const char* banned : {"dofile", "loadfile", "load", "loadstring", "collectgarbage"}) {
        lua_pushnil(m_L); lua_setglobal(m_L, banned);
    }

    luaL_newmetatable(m_L, kEntityMeta);
    lua_pushvalue(m_L, -1);
    lua_setfield(m_L, -2, "__index");
    luaL_setfuncs(m_L, kEntityMethods, 0);
    lua_pop(m_L, 1);

    lua_newtable(m_L);
    luaL_setfuncs(m_L, kHelaFunctions, 0);
    lua_setglobal(m_L, "hela");

    for (const auto& rec : scene->GetEntities()) {
        if (!rec.HasScript || !rec.Script.Enabled || rec.Script.Path.empty()) continue;
        Instance inst;
        inst.EntityID = rec.ID;
        inst.Path = rec.Script.Path;
        m_Instances.push_back(inst);
    }
    const size_t initialCount = m_Instances.size();
    for (size_t i = 0; i < initialCount; ++i) {
        if (!LoadInstance(m_Instances[i])) { m_Instances[i].Failed = true; continue; }
        if (auto* rec = scene->FindRecord(m_Instances[i].EntityID)) {
            lua_rawgeti(m_L, LUA_REGISTRYINDEX, m_Instances[i].EnvRef);
            lua_getfield(m_L, -1, "OnInteract");
            rec->Script.HasOnInteract = lua_isfunction(m_L, -1);
            lua_pop(m_L, 2);
        }
        CallCallback(m_Instances[i], "OnStart", false, 0.0f);
    }
    Log("Started " + std::to_string(m_Instances.size()) + " script(s), " + std::to_string(GetFailedCount()) + " failed");
    return m_Instances.size();
}

bool ScriptEngine::AttachOrReloadScript(uint32_t entityID, const std::string& path) {
    if (!m_Scene) return false;
    EntityRecord* rec = m_Scene->FindRecord(entityID);
    if (!rec) return false;
    rec->Script = ScriptComponent(path);
    rec->Script.Enabled = !path.empty();
    rec->HasScript = !path.empty();
    if (!m_L || path.empty()) return true;

    ScriptEngine* prevEngine = g_Engine;
    g_Engine = this;

    size_t targetIdx = m_Instances.size();
    for (size_t i = 0; i < m_Instances.size(); ++i) {
        if (m_Instances[i].EntityID == entityID) {
            if (m_Instances[i].EnvRef >= 0) {
                luaL_unref(m_L, LUA_REGISTRYINDEX, m_Instances[i].EnvRef);
                m_Instances[i].EnvRef = -1;
            }
            m_Instances[i].Path = path;
            m_Instances[i].Failed = false;
            m_Instances[i].InsideTrigger = false;
            targetIdx = i;
            break;
        }
    }
    if (targetIdx == m_Instances.size()) {
        Instance inst;
        inst.EntityID = entityID;
        inst.Path = path;
        m_Instances.push_back(std::move(inst));
    }

    bool ok = LoadInstance(m_Instances[targetIdx]);
    if (!ok) {
        m_Instances[targetIdx].Failed = true;
    } else {
        if (auto* r = m_Scene->FindRecord(entityID)) {
            lua_rawgeti(m_L, LUA_REGISTRYINDEX, m_Instances[targetIdx].EnvRef);
            lua_getfield(m_L, -1, "OnInteract");
            r->Script.HasOnInteract = lua_isfunction(m_L, -1);
            lua_pop(m_L, 2);
        }
        CallCallback(m_Instances[targetIdx], "OnStart", false, 0.0f);
    }
    g_Engine = prevEngine;
    return ok;
}

namespace {
// Bounds every Lua call so a runaway script (e.g. `while true do end`) cannot
// freeze the whole engine. The hook raises a normal Lua error, which pcall
// turns into a logged failure and the script gets disabled.
constexpr int kMaxInstructionsPerCall = 250000;

void ScriptBudgetHook(lua_State* L, lua_Debug* ar) {
    (void)ar;
    luaL_error(L, "script exceeded its instruction budget (possible infinite loop)");
}
} // namespace

bool ScriptEngine::LoadInstance(Instance& inst) {
    if (luaL_loadfile(m_L, inst.Path.c_str()) != LUA_OK) {
        Log("ERROR loading '" + inst.Path + "': " + lua_tostring(m_L, -1));
        lua_pop(m_L, 1);
        return false;
    }
    // Private environment per script: reads fall through to globals, writes stay local.
    lua_newtable(m_L);                       // env
    lua_newtable(m_L);                       // metatable
    lua_pushglobaltable(m_L);
    lua_setfield(m_L, -2, "__index");
    lua_setmetatable(m_L, -2);
    lua_pushvalue(m_L, -1);
    inst.EnvRef = luaL_ref(m_L, LUA_REGISTRYINDEX);
    if (!lua_setupvalue(m_L, -2, 1)) lua_pop(m_L, 1);   // chunk's _ENV = env

    lua_sethook(m_L, ScriptBudgetHook, LUA_MASKCOUNT, kMaxInstructionsPerCall);
    const int runResult = lua_pcall(m_L, 0, 0, 0);
    lua_sethook(m_L, nullptr, 0, 0);
    if (runResult != LUA_OK) {
        Log("ERROR running '" + inst.Path + "': " + lua_tostring(m_L, -1));
        lua_pop(m_L, 1);
        return false;
    }
    return true;
}

bool ScriptEngine::CallCallback(Instance& inst, const char* name, bool pushDt, float dt) {
    if (!m_L || inst.Failed || inst.EnvRef < 0) return false;
    lua_rawgeti(m_L, LUA_REGISTRYINDEX, inst.EnvRef);
    lua_getfield(m_L, -1, name);
    lua_remove(m_L, -2);
    if (!lua_isfunction(m_L, -1)) { lua_pop(m_L, 1); return true; }   // callback is optional
    PushEntity(inst.EntityID);
    int nargs = 1;
    if (pushDt) { lua_pushnumber(m_L, dt); nargs = 2; }
    lua_sethook(m_L, ScriptBudgetHook, LUA_MASKCOUNT, kMaxInstructionsPerCall);
    const int callResult = lua_pcall(m_L, nargs, 0, 0);
    lua_sethook(m_L, nullptr, 0, 0);
    if (callResult != LUA_OK) {
        Log("ERROR in " + inst.Path + ":" + name + ": " + lua_tostring(m_L, -1) + "  (script disabled)");
        lua_pop(m_L, 1);
        inst.Failed = true;
        return false;
    }
    return true;
}

bool ScriptEngine::CallCollisionCallback(Instance& inst, const char* name, uint32_t otherID, const Vec3& normal, float impulse) {
    if (!m_L || inst.Failed || inst.EnvRef < 0) return false;
    lua_rawgeti(m_L, LUA_REGISTRYINDEX, inst.EnvRef);
    lua_getfield(m_L, -1, name);
    lua_remove(m_L, -2);
    if (!lua_isfunction(m_L, -1)) { lua_pop(m_L, 1); return true; }
    PushEntity(inst.EntityID);
    PushEntity(otherID);
    lua_pushnumber(m_L, normal.x);
    lua_pushnumber(m_L, normal.y);
    lua_pushnumber(m_L, normal.z);
    lua_pushnumber(m_L, impulse);
    lua_sethook(m_L, ScriptBudgetHook, LUA_MASKCOUNT, kMaxInstructionsPerCall);
    const int callResult = lua_pcall(m_L, 6, 0, 0);
    lua_sethook(m_L, nullptr, 0, 0);
    if (callResult != LUA_OK) {
        Log("ERROR in " + inst.Path + ":" + name + ": " + lua_tostring(m_L, -1) + "  (script disabled)");
        lua_pop(m_L, 1);
        inst.Failed = true;
        return false;
    }
    return true;
}

bool ScriptEngine::CallTriggerCallback(Instance& inst, const char* name, uint32_t activatorID) {
    if (!m_L || inst.Failed || inst.EnvRef < 0) return false;
    lua_rawgeti(m_L, LUA_REGISTRYINDEX, inst.EnvRef);
    lua_getfield(m_L, -1, name);
    lua_remove(m_L, -2);
    if (!lua_isfunction(m_L, -1)) { lua_pop(m_L, 1); return true; }
    PushEntity(inst.EntityID);
    PushEntity(activatorID);
    lua_sethook(m_L, ScriptBudgetHook, LUA_MASKCOUNT, kMaxInstructionsPerCall);
    const int callResult = lua_pcall(m_L, 2, 0, 0);
    lua_sethook(m_L, nullptr, 0, 0);
    if (callResult != LUA_OK) {
        Log("ERROR in " + inst.Path + ":" + name + ": " + lua_tostring(m_L, -1) + "  (script disabled)");
        lua_pop(m_L, 1);
        inst.Failed = true;
        return false;
    }
    return true;
}

void ScriptEngine::ProcessPendingSceneLoad() {
    if (!m_Scene || !m_Scene->HasPendingSceneLoad()) return;
    std::string nextPath = m_Scene->ConsumePendingSceneLoad();
    Scene* targetScene = m_Scene;
    Camera3D* activeCam = m_Camera;
    // Keep the pre-Play snapshot across the level load so Stop can restore the original scene.
    Scene::PlaySnapshot savedSnapshot;
    const bool hadSnapshot = targetScene->DetachPlaySnapshot(savedSnapshot);
    Stop();
    if (SceneSerializer::Load(nextPath, *targetScene)) {
        targetScene->SetState(SceneState::Play);
        if (hadSnapshot) targetScene->ReattachPlaySnapshot(std::move(savedSnapshot));
        m_Camera = activeCam;
        Start(targetScene);
        m_Camera = nullptr;
    } else {
        if (hadSnapshot) targetScene->ReattachPlaySnapshot(std::move(savedSnapshot));
        Log("ERROR: hela.load_scene failed to load '" + nextPath + "'");
    }
}

void ScriptEngine::Update(float deltaTime, Camera3D& camera) {
    if (!m_L || !m_Scene) return;
    if (m_Scene->GetGeneration() != m_SceneGeneration) {   // scene was cleared/reloaded underneath us
        Stop();
        return;
    }
    m_Scene->ClearUICommands();
    g_Engine = this;
    m_Camera = &camera;
    m_Time += deltaTime;
    if (deltaTime > 0.0005f) {
        const float instFps = std::clamp(1.0f / deltaTime, 1.0f, 500.0f);
        g_SmoothedFps = g_SmoothedFps * 0.92f + instFps * 0.08f;
    }

    const Vec3 playerFeet = camera.GetPlayerPosition();
    const Vec3 playerTorso = playerFeet + Vec3(0.0f, 0.9f, 0.0f);

    uint32_t playerID = 0;
    if (m_Scene) {
        for (const auto& e : m_Scene->GetEntities()) {
            if (IsPlayerEntity(e)) { playerID = e.ID; break; }
        }
    }

    // 1. Process Physical Collision Events from Jolt Physics (Physical hits/impacts & separations)
    if (m_Physics) {
        auto collisionEvents = m_Physics->PopCollisionEvents();
        for (const auto& evt : collisionEvents) {
            const char* cbName = evt.IsAdded ? "OnCollisionEnter" : "OnCollisionExit";
            for (size_t i = 0; i < m_Instances.size(); ++i) {
                if (m_Instances[i].Failed) continue;
                if (m_Instances[i].EntityID == evt.EntityA) {
                    CallCollisionCallback(m_Instances[i], cbName, evt.EntityB, evt.Normal, evt.RelativeVelocity);
                } else if (m_Instances[i].EntityID == evt.EntityB) {
                    CallCollisionCallback(m_Instances[i], cbName, evt.EntityA, Vec3{-evt.Normal.x, -evt.Normal.y, -evt.Normal.z}, evt.RelativeVelocity);
                }
            }
        }
    }

    for (size_t i = 0; i < m_Instances.size(); ++i) {
        if (m_Instances[i].Failed) continue;
        const EntityRecord* rec = m_Scene->FindRecord(m_Instances[i].EntityID);
        if (!rec || !rec->Tag.Active) continue;

        // Check Trigger Volume (Collider.IsTrigger) enter/exit transitions for all overlapping activators
        if (rec->HasCollider && rec->Collider.Enabled && rec->Collider.IsTrigger) {
            TransformComponent worldTf = rec->Transform;
            if (rec->ParentID != 0) {
                worldTf.Position = m_Scene->GetWorldPosition(rec->ID);
            }
            AABB trigBox = rec->Collider.GetWorldAABB(worldTf);
            auto containsPt = [&](const Vec3& p) {
                return p.x >= trigBox.min.x && p.x <= trigBox.max.x &&
                       p.y >= trigBox.min.y && p.y <= trigBox.max.y &&
                       p.z >= trigBox.min.z && p.z <= trigBox.max.z;
            };

            std::unordered_set<uint32_t> currentActivators;
            if (containsPt(playerFeet) || containsPt(playerTorso)) {
                currentActivators.insert(playerID);
            }
            if (m_Scene) {
                for (const auto& other : m_Scene->GetEntities()) {
                    if (other.ID == rec->ID || other.ID == playerID || !other.Tag.Active) continue;
                    if (!other.HasRigidBody && !other.HasCollider) continue;
                    Vec3 oPos = m_Scene->GetWorldPosition(other.ID);
                    if (containsPt(oPos)) {
                        currentActivators.insert(other.ID);
                    }
                }
            }

            std::vector<uint32_t> entered;
            std::vector<uint32_t> exited;
            for (uint32_t id : currentActivators) {
                if (m_Instances[i].ActiveTriggerActivators.find(id) == m_Instances[i].ActiveTriggerActivators.end()) {
                    entered.push_back(id);
                }
            }
            for (uint32_t id : m_Instances[i].ActiveTriggerActivators) {
                if (currentActivators.find(id) == currentActivators.end()) {
                    exited.push_back(id);
                }
            }
            m_Instances[i].ActiveTriggerActivators = std::move(currentActivators);
            m_Instances[i].InsideTrigger = !m_Instances[i].ActiveTriggerActivators.empty();

            for (uint32_t id : entered) {
                if (!m_Instances[i].Failed) {
                    CallTriggerCallback(m_Instances[i], "OnTriggerEnter", id);
                }
            }
            for (uint32_t id : exited) {
                if (!m_Instances[i].Failed) {
                    CallTriggerCallback(m_Instances[i], "OnTriggerExit", id);
                }
            }
        }

        if (m_Instances[i].Failed) continue;
        rec = m_Scene->FindRecord(m_Instances[i].EntityID);
        if (!rec || !rec->Tag.Active) continue;
        CallCallback(m_Instances[i], "OnUpdate", true, deltaTime);
    }
    ProcessPendingSceneLoad();
    m_Camera = nullptr;
}

bool ScriptEngine::InvokeUIButtonClick(const std::string& elementName, const std::string& eventName) {
    if (!m_L || !m_Scene) return false;
    ScriptEngine* prevEngine = g_Engine;
    g_Engine = this;

    bool invoked = false;
    for (auto& inst : m_Instances) {
        if (inst.Failed || inst.EnvRef < 0) continue;
        lua_rawgeti(m_L, LUA_REGISTRYINDEX, inst.EnvRef);
        lua_getfield(m_L, -1, "OnUIButtonClick");
        lua_remove(m_L, -2);
        if (lua_isfunction(m_L, -1)) {
            PushEntity(inst.EntityID);
            lua_pushlstring(m_L, elementName.data(), elementName.size());
            lua_pushlstring(m_L, eventName.data(), eventName.size());
            lua_sethook(m_L, ScriptBudgetHook, LUA_MASKCOUNT, kMaxInstructionsPerCall);
            const int callResult = lua_pcall(m_L, 3, 0, 0);
            lua_sethook(m_L, nullptr, 0, 0);
            if (callResult != LUA_OK) {
                Log("ERROR in " + inst.Path + ":OnUIButtonClick: " + lua_tostring(m_L, -1) + "  (script disabled)");
                lua_pop(m_L, 1);
                inst.Failed = true;
            } else {
                invoked = true;
            }
        } else {
            lua_pop(m_L, 1);
        }
    }

    ProcessPendingSceneLoad();
    g_Engine = prevEngine;
    return invoked;
}

bool ScriptEngine::InvokeCustomEvent(const std::string& eventName, Camera3D* camera) {
    if (!m_L || !m_Scene || eventName.empty()) return false;
    ScriptEngine* prevEngine = g_Engine;
    Camera3D* prevCam = m_Camera;
    g_Engine = this;
    if (camera) m_Camera = camera;

    bool invoked = false;
    for (auto& inst : m_Instances) {
        if (inst.Failed || inst.EnvRef < 0) continue;
        // 1. Try generic OnCustomEvent(self, eventName)
        lua_rawgeti(m_L, LUA_REGISTRYINDEX, inst.EnvRef);
        lua_getfield(m_L, -1, "OnCustomEvent");
        lua_remove(m_L, -2);
        if (lua_isfunction(m_L, -1)) {
            PushEntity(inst.EntityID);
            lua_pushlstring(m_L, eventName.data(), eventName.size());
            lua_sethook(m_L, ScriptBudgetHook, LUA_MASKCOUNT, kMaxInstructionsPerCall);
            const int res = lua_pcall(m_L, 2, 0, 0);
            lua_sethook(m_L, nullptr, 0, 0);
            if (res != LUA_OK) {
                Log("ERROR in " + inst.Path + ":OnCustomEvent: " + lua_tostring(m_L, -1));
                lua_pop(m_L, 1);
            } else {
                invoked = true;
            }
        } else {
            lua_pop(m_L, 1);
        }

        // 2. Try matching function name directly in script environment (e.g. "on_intro_done")
        lua_rawgeti(m_L, LUA_REGISTRYINDEX, inst.EnvRef);
        lua_getfield(m_L, -1, eventName.c_str());
        lua_remove(m_L, -2);
        if (lua_isfunction(m_L, -1)) {
            PushEntity(inst.EntityID);
            lua_sethook(m_L, ScriptBudgetHook, LUA_MASKCOUNT, kMaxInstructionsPerCall);
            const int res = lua_pcall(m_L, 1, 0, 0);
            lua_sethook(m_L, nullptr, 0, 0);
            if (res != LUA_OK) {
                Log("ERROR in " + inst.Path + ":" + eventName + ": " + lua_tostring(m_L, -1));
                lua_pop(m_L, 1);
            } else {
                invoked = true;
            }
        } else {
            lua_pop(m_L, 1);
        }
    }

    ProcessPendingSceneLoad();
    m_Camera = prevCam;
    g_Engine = prevEngine;
    return invoked;
}

bool ScriptEngine::InvokeInteract(uint32_t entityID, Camera3D* camera) {
    if (!m_L || !m_Scene) return false;
    ScriptEngine* prevEngine = g_Engine;
    Camera3D* prevCam = m_Camera;
    g_Engine = this;
    if (camera) m_Camera = camera;

    bool invoked = false;
    for (auto& inst : m_Instances) {
        if (inst.EntityID == entityID && !inst.Failed) {
            invoked = CallCallback(inst, "OnInteract", false, 0.0f);
            break;
        }
    }

    ProcessPendingSceneLoad();
    m_Camera = prevCam;
    g_Engine = prevEngine;
    return invoked;
}

bool ScriptEngine::InvokeDamage(uint32_t entityID, float amount, Camera3D* camera) {
    if (!m_Scene) return false;
    EntityRecord* rec = m_Scene->FindRecord(entityID);
    if (!rec || !rec->Tag.Active) return false;

    rec->Health -= amount;
    if (rec->HasInteractive) {
        rec->Interactive.Health = rec->Health;
    }

    if (!m_L) return true;
    ScriptEngine* prevEngine = g_Engine;
    Camera3D* prevCam = m_Camera;
    g_Engine = this;
    if (camera) m_Camera = camera;

    bool invoked = false;
    for (auto& inst : m_Instances) {
        if (inst.EntityID == entityID && !inst.Failed && inst.EnvRef >= 0) {
            lua_rawgeti(m_L, LUA_REGISTRYINDEX, inst.EnvRef);
            lua_getfield(m_L, -1, "OnDamage");
            lua_remove(m_L, -2);
            if (lua_isfunction(m_L, -1)) {
                PushEntity(inst.EntityID);
                lua_pushnumber(m_L, amount);
                lua_pushnumber(m_L, rec->Health);
                if (lua_pcall(m_L, 3, 0, 0) != LUA_OK) {
                    Log("ERROR in " + inst.Path + ":OnDamage: " + lua_tostring(m_L, -1) + "  (script disabled)");
                    lua_pop(m_L, 1);
                    inst.Failed = true;
                } else {
                    invoked = true;
                }
            } else {
                lua_pop(m_L, 1);
            }
            break;
        }
    }

    ProcessPendingSceneLoad();
    m_Camera = prevCam;
    g_Engine = prevEngine;
    return invoked;
}

void ScriptEngine::Stop() {
    if (m_Scene && m_Scene->GetGeneration() == m_SceneGeneration) {
        m_Scene->ClearUICommands();
    }
    if (m_L) {
        g_Engine = this;
        if (m_Scene && m_Scene->GetGeneration() == m_SceneGeneration) {
            for (auto& inst : m_Instances) CallCallback(inst, "OnStop", false, 0.0f);
        }
        lua_close(m_L);
        m_L = nullptr;
    }
    if (g_Engine == this) g_Engine = nullptr;
    m_Instances.clear();
    m_Scene = nullptr;
    m_Camera = nullptr;
}

double ScriptEngine::GetGlobalNumber(const std::string& key, double defaultVal) const {
    auto it = g_Blackboard.find(key);
    return (it != g_Blackboard.end()) ? it->second : defaultVal;
}

} // namespace Hela
