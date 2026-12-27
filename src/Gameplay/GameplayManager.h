#pragma once

#include <memory>
#include "../Math/HelaMath.h"

namespace Hela {

class Scene;
class Camera3D;
class AudioEngine;
class ParticleSystem;
class Terrain;
struct NavGrid;

class CombatSystem;
class RogueGuardian;
class BattleRoyaleSystem;
class SurvivalSystem;
using TheLastOfUsSystem = SurvivalSystem;
class DialogueManager;
class QuestManager;

class GameplayManager {
public:
    GameplayManager();
    ~GameplayManager();

    bool Initialize();
    void Update(float deltaTime, Scene* scene, Camera3D& camera, AudioEngine* audio, ParticleSystem* particles, Terrain* terrain, NavGrid* navGrid);
    void Reset();

    [[nodiscard]] CombatSystem* GetCombatSystem() const noexcept { return m_CombatSystem.get(); }
    [[nodiscard]] RogueGuardian* GetRogueGuardian() const noexcept { return m_RogueGuardian.get(); }
    [[nodiscard]] BattleRoyaleSystem* GetBattleRoyale() const noexcept { return m_BattleRoyale.get(); }
    [[nodiscard]] SurvivalSystem* GetSurvivalSystem() const noexcept { return m_SurvivalSystem.get(); }
    [[nodiscard]] DialogueManager* GetDialogueManager() const noexcept { return m_DialogueManager.get(); }
    [[nodiscard]] QuestManager* GetQuestManager() const noexcept { return m_QuestManager.get(); }

private:
    std::unique_ptr<CombatSystem> m_CombatSystem;
    std::unique_ptr<RogueGuardian> m_RogueGuardian;
    std::unique_ptr<BattleRoyaleSystem> m_BattleRoyale;
    std::unique_ptr<SurvivalSystem> m_SurvivalSystem;
    std::unique_ptr<DialogueManager> m_DialogueManager;
    std::unique_ptr<QuestManager> m_QuestManager;
};

} // namespace Hela
