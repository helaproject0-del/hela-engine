#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <functional>

namespace Hela {

class AudioEngine;
class QuestManager;

// Represents a choice option presented to the player during dialogue.
struct DialogueChoice {
    std::string Text;
    std::string TargetNodeId;
    std::string RequiredQuestId;     // Optional: Quest condition
    int RequiredQuestState = -1;     // -1: Any, 0: NotStarted, 1: Active, 2: Completed, 3: Failed
    std::string TriggerEvent;        // Dispatched when this choice is selected
};

// Represents a single speech node within a dialogue tree.
struct DialogueNode {
    std::string Id;
    std::string Speaker;
    std::string Text;
    std::string AudioFile;           // Voice-over audio file (auto-triggers ducking)
    std::string NextNodeId;          // Fallback or linear next node
    std::string TriggerEvent;        // Dispatched when entering this node
    std::vector<DialogueChoice> Choices;
};

// Data-driven dialogue file container (.hela_dlg)
class DialogueAsset {
public:
    std::string Name;
    std::string StartNodeId = "start";
    std::unordered_map<std::string, DialogueNode> Nodes;

    bool Load(const std::string& filepath);
    bool Save(const std::string& filepath) const;

    void AddNode(const DialogueNode& node) { Nodes[node.Id] = node; }
    [[nodiscard]] const DialogueNode* GetNode(const std::string& id) const {
        auto it = Nodes.find(id);
        return it != Nodes.end() ? &it->second : nullptr;
    }
    [[nodiscard]] bool HasNode(const std::string& id) const { return Nodes.find(id) != Nodes.end(); }
    void Clear() { Nodes.clear(); Name.clear(); StartNodeId = "start"; }
};

// Runtime manager that tracks conversation progression, choices, and audio ducking.
class DialogueManager {
public:
    DialogueManager();
    ~DialogueManager() = default;

    // Load and initiate a dialogue sequence
    bool StartDialogue(const std::string& filepath, const std::string& startNodeId = "");
    bool StartDialogue(const DialogueAsset& asset, const std::string& startNodeId = "");
    void StopDialogue();

    [[nodiscard]] bool IsActive() const noexcept { return m_IsActive; }
    [[nodiscard]] const DialogueNode* GetCurrentNode() const;
    [[nodiscard]] std::string GetCurrentSpeaker() const;
    [[nodiscard]] std::string GetCurrentText() const;
    [[nodiscard]] std::string GetCurrentAudioFile() const;
    [[nodiscard]] const std::string& GetCurrentNodeId() const noexcept { return m_CurrentNodeId; }
    [[nodiscard]] const std::string& GetCurrentFilePath() const noexcept { return m_CurrentFilePath; }

    // Choice handling
    [[nodiscard]] std::vector<DialogueChoice> GetAvailableChoices(const QuestManager* questMgr = nullptr) const;
    bool SelectChoice(size_t index, QuestManager* questMgr = nullptr);
    bool Advance(QuestManager* questMgr = nullptr);

    // Audio integration
    void SetAudioEngine(AudioEngine* audio) noexcept { m_AudioEngine = audio; }
    AudioEngine* GetAudioEngine() const noexcept { return m_AudioEngine; }

    // Event hooks (for ScriptEngine / gameplay listeners)
    std::function<void(const std::string& eventName)> OnDialogueEvent;
    std::function<void(const std::string& speaker, const std::string& text)> OnNodeChanged;
    std::function<void()> OnDialogueFinished;

    [[nodiscard]] const DialogueAsset& GetCurrentAsset() const noexcept { return m_CurrentAsset; }

    // Built-in cinematic subtitle & branching choice HUD overlay
    void RenderHUD(int screenWidth, int screenHeight, QuestManager* questMgr = nullptr);

private:
    void JumpToNode(const std::string& nodeId, QuestManager* questMgr = nullptr);

    AudioEngine* m_AudioEngine = nullptr;
    DialogueAsset m_CurrentAsset;
    std::string m_CurrentFilePath;
    std::string m_CurrentNodeId;
    bool m_IsActive = false;
};

} // namespace Hela
