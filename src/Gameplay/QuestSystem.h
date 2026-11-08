#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <functional>

namespace Hela {

enum class QuestState {
    NotStarted = 0,
    Active = 1,
    Completed = 2,
    Failed = 3
};

enum class ObjectiveType {
    Custom = 0,
    TalkTo = 1,
    Kill = 2,
    Collect = 3,
    ReachLocation = 4
};

struct QuestObjective {
    std::string Id;
    std::string Description;
    ObjectiveType Type = ObjectiveType::Custom;
    std::string Target;
    int RequiredCount = 1;
    int CurrentCount = 0;
    bool IsCompleted = false;
};

struct Quest {
    std::string Id;
    std::string Title;
    std::string Description;
    QuestState State = QuestState::NotStarted;
    std::vector<QuestObjective> Objectives;
    int RewardExp = 0;
    std::string RewardItem;
    std::string NextQuestId;

    [[nodiscard]] bool AreAllObjectivesComplete() const {
        if (Objectives.empty()) return true;
        for (const auto& obj : Objectives) {
            if (!obj.IsCompleted) return false;
        }
        return true;
    }

    [[nodiscard]] QuestObjective* GetObjective(const std::string& objId) {
        for (auto& obj : Objectives) {
            if (obj.Id == objId) return &obj;
        }
        return nullptr;
    }

    [[nodiscard]] const QuestObjective* GetObjective(const std::string& objId) const {
        for (const auto& obj : Objectives) {
            if (obj.Id == objId) return &obj;
        }
        return nullptr;
    }
};

// Data-driven quest manager handling quest progressions, objectives, and auto-chaining
class QuestManager {
public:
    QuestManager();
    ~QuestManager() = default;

    // Load .hela_quest file
    bool LoadQuest(const std::string& filepath);
    bool SaveQuest(const std::string& filepath, const std::string& questId) const;

    void RegisterQuest(const Quest& quest);
    bool StartQuest(const std::string& questId);
    bool AdvanceObjective(const std::string& questId, const std::string& objectiveId, int amount = 1);
    bool SetObjectiveProgress(const std::string& questId, const std::string& objectiveId, int count);
    bool CompleteObjective(const std::string& questId, const std::string& objectiveId);
    bool CompleteQuest(const std::string& questId);
    bool FailQuest(const std::string& questId);

    [[nodiscard]] Quest* GetQuest(const std::string& questId);
    [[nodiscard]] const Quest* GetQuest(const std::string& questId) const;
    [[nodiscard]] std::vector<const Quest*> GetActiveQuests() const;
    [[nodiscard]] std::vector<const Quest*> GetAllQuests() const;
    [[nodiscard]] QuestState GetQuestState(const std::string& questId) const;
    [[nodiscard]] bool IsQuestActive(const std::string& questId) const;
    [[nodiscard]] bool IsQuestCompleted(const std::string& questId) const;

    void Clear();

    // Event hooks
    std::function<void(const std::string& questId)> OnQuestStarted;
    std::function<void(const std::string& questId, const std::string& objectiveId)> OnObjectiveUpdated;
    std::function<void(const std::string& questId)> OnQuestCompleted;
    std::function<void(const std::string& questId)> OnQuestFailed;

private:
    std::unordered_map<std::string, Quest> m_Quests;
    std::vector<std::string> m_QuestOrder;
};

} // namespace Hela
