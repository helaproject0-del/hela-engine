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
class TheLastOfUsSystem;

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
    [[nodiscard]] TheLastOfUsSystem* GetSurvivalSystem() const noexcept { return m_SurvivalSystem.get(); }

private:
    std::unique_ptr<CombatSystem> m_CombatSystem;
    std::unique_ptr<RogueGuardian> m_RogueGuardian;
    std::unique_ptr<BattleRoyaleSystem> m_BattleRoyale;
    std::unique_ptr<TheLastOfUsSystem> m_SurvivalSystem;
};

} // namespace Hela
