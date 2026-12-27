#include "GameplayManager.h"
#include "DialogueSystem.h"
#include "QuestSystem.h"
#include "../Combat/CombatSystem.h"
#include "../Combat/RogueGuardian.h"
#include "../Combat/BattleRoyaleSystem.h"
#include "../Combat/SurvivalSystem.h"
#include "../Scene/Scene.h"
#include "../Renderer/Camera.h"
#include "../Audio/AudioEngine.h"
#include "../Renderer/ParticleSystem.h"
#include "../Renderer/Terrain.h"
#include "../AI/Navigation.h"
#include <iostream>

namespace Hela {

GameplayManager::GameplayManager() {
    Initialize();
}

GameplayManager::~GameplayManager() = default;

bool GameplayManager::Initialize() {
    m_CombatSystem = std::make_unique<CombatSystem>();
    m_RogueGuardian = std::make_unique<RogueGuardian>();
    m_BattleRoyale = std::make_unique<BattleRoyaleSystem>();
    m_SurvivalSystem = std::make_unique<SurvivalSystem>();
    m_DialogueManager = std::make_unique<DialogueManager>();
    m_QuestManager = std::make_unique<QuestManager>();
    return true;
}

void GameplayManager::Update(float deltaTime, Scene* scene, Camera3D& camera, AudioEngine* audio, ParticleSystem* particles, Terrain* terrain, NavGrid* navGrid) {
    if (m_DialogueManager) {
        m_DialogueManager->SetAudioEngine(audio);
    }

    const bool isPlaying = scene && scene->IsPlaying();
    const bool isBattleRoyaleScene = (scene && scene->GetGameplayMode() == GameplayMode::BattleRoyale);
    const bool isTLOUScene = (scene && scene->GetGameplayMode() == GameplayMode::Survival);

    if (m_CombatSystem) {
        m_CombatSystem->Update(deltaTime, scene, &camera);
    }
    if (m_RogueGuardian && m_RogueGuardian->IsEnabled()) {
        m_RogueGuardian->Update(deltaTime, camera, m_CombatSystem.get(), particles, audio, navGrid);
    }
    if (m_BattleRoyale) {
        m_BattleRoyale->SetEnabled(isBattleRoyaleScene);
        if (isBattleRoyaleScene && isPlaying) {
            m_BattleRoyale->Update(deltaTime, camera, m_CombatSystem.get(), particles, audio, terrain);
        }
    }
    if (m_SurvivalSystem) {
        m_SurvivalSystem->SetEnabled(isTLOUScene);
        if (isTLOUScene && isPlaying) {
            if (!m_SurvivalSystem->IsInitialized()) {
                m_SurvivalSystem->ResetGame(&camera, m_CombatSystem.get());
            }
            std::vector<AABB> activeCols;
            if (scene) {
                activeCols = scene->GetActiveColliders();
            }
            m_SurvivalSystem->Update(deltaTime, camera, m_CombatSystem.get(), particles, audio, terrain,
                                     scene ? &activeCols : nullptr);
        }
    }
}

void GameplayManager::Reset() {
    if (m_CombatSystem) m_CombatSystem->HealPlayer(100.0f);
    if (m_RogueGuardian) m_RogueGuardian->Reset();
}

} // namespace Hela
