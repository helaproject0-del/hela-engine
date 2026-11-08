#include "QuestSystem.h"

#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <filesystem>

namespace Hela {

namespace {

std::string Trim(const std::string& str) {
    size_t first = str.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = str.find_last_not_of(" \t\r\n");
    return str.substr(first, (last - first + 1));
}

std::vector<std::string> Split(const std::string& str, char delim) {
    std::vector<std::string> tokens;
    std::stringstream ss(str);
    std::string item;
    while (std::getline(ss, item, delim)) {
        tokens.push_back(Trim(item));
    }
    return tokens;
}

ObjectiveType ParseObjectiveType(const std::string& str) {
    if (str == "TalkTo" || str == "talk") return ObjectiveType::TalkTo;
    if (str == "Kill" || str == "kill") return ObjectiveType::Kill;
    if (str == "Collect" || str == "collect") return ObjectiveType::Collect;
    if (str == "ReachLocation" || str == "reach" || str == "location") return ObjectiveType::ReachLocation;
    return ObjectiveType::Custom;
}

const char* ObjectiveTypeToString(ObjectiveType type) {
    switch (type) {
        case ObjectiveType::TalkTo: return "TalkTo";
        case ObjectiveType::Kill: return "Kill";
        case ObjectiveType::Collect: return "Collect";
        case ObjectiveType::ReachLocation: return "ReachLocation";
        default: return "Custom";
    }
}

} // namespace

QuestManager::QuestManager() = default;

void QuestManager::Clear() {
    m_Quests.clear();
    m_QuestOrder.clear();
}

void QuestManager::RegisterQuest(const Quest& quest) {
    if (m_Quests.find(quest.Id) == m_Quests.end()) {
        m_QuestOrder.push_back(quest.Id);
    }
    m_Quests[quest.Id] = quest;
}

bool QuestManager::LoadQuest(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) return false;

    Quest currentQuest;
    bool inQuest = false;
    std::string line;

    while (std::getline(file, line)) {
        std::string trimmed = Trim(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';') continue;

        if (trimmed.rfind("HELA_QUEST_FILE", 0) == 0) {
            continue;
        } else if (trimmed.rfind("QUEST ", 0) == 0) {
            if (inQuest && !currentQuest.Id.empty()) {
                RegisterQuest(currentQuest);
            }
            currentQuest = Quest();
            currentQuest.Id = Trim(trimmed.substr(6));
            inQuest = true;
        } else if (inQuest) {
            if (trimmed.rfind("TITLE ", 0) == 0) {
                currentQuest.Title = Trim(trimmed.substr(6));
            } else if (trimmed.rfind("DESCRIPTION ", 0) == 0) {
                currentQuest.Description = Trim(trimmed.substr(12));
            } else if (trimmed.rfind("REWARD_EXP ", 0) == 0) {
                try { currentQuest.RewardExp = std::stoi(Trim(trimmed.substr(11))); } catch (...) {}
            } else if (trimmed.rfind("REWARD_ITEM ", 0) == 0) {
                currentQuest.RewardItem = Trim(trimmed.substr(12));
            } else if (trimmed.rfind("NEXT_QUEST ", 0) == 0) {
                currentQuest.NextQuestId = Trim(trimmed.substr(11));
            } else if (trimmed.rfind("OBJECTIVE ", 0) == 0) {
                std::string objDef = Trim(trimmed.substr(10));
                std::vector<std::string> parts = Split(objDef, '|');
                if (parts.size() >= 2) {
                    QuestObjective obj;
                    obj.Id = parts[0];
                    obj.Description = parts[1];
                    if (parts.size() > 2) obj.Type = ParseObjectiveType(parts[2]);
                    if (parts.size() > 3) obj.Target = parts[3];
                    if (parts.size() > 4) {
                        try { obj.RequiredCount = std::stoi(parts[4]); } catch (...) { obj.RequiredCount = 1; }
                    }
                    currentQuest.Objectives.push_back(obj);
                }
            }
        }
    }

    if (inQuest && !currentQuest.Id.empty()) {
        RegisterQuest(currentQuest);
    }

    return inQuest && !currentQuest.Id.empty();
}

bool QuestManager::SaveQuest(const std::string& filepath, const std::string& questId) const {
    const auto* q = GetQuest(questId);
    if (!q) return false;

    std::filesystem::path p(filepath);
    if (p.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
    }

    std::ofstream out(filepath);
    if (!out.is_open()) return false;

    out << "HELA_QUEST_FILE 1.0\n";
    out << "QUEST " << q->Id << "\n";
    out << "TITLE " << q->Title << "\n";
    out << "DESCRIPTION " << q->Description << "\n";
    if (q->RewardExp > 0) out << "REWARD_EXP " << q->RewardExp << "\n";
    if (!q->RewardItem.empty()) out << "REWARD_ITEM " << q->RewardItem << "\n";
    if (!q->NextQuestId.empty()) out << "NEXT_QUEST " << q->NextQuestId << "\n";

    for (const auto& obj : q->Objectives) {
        out << "OBJECTIVE " << obj.Id << " | " << obj.Description << " | "
            << ObjectiveTypeToString(obj.Type) << " | " << obj.Target << " | "
            << obj.RequiredCount << "\n";
    }

    return true;
}

bool QuestManager::StartQuest(const std::string& questId) {
    auto it = m_Quests.find(questId);
    if (it == m_Quests.end()) return false;

    if (it->second.State == QuestState::Active) return true; // Already active

    it->second.State = QuestState::Active;
    if (OnQuestStarted) {
        OnQuestStarted(questId);
    }
    return true;
}

bool QuestManager::AdvanceObjective(const std::string& questId, const std::string& objectiveId, int amount) {
    auto* q = GetQuest(questId);
    if (!q || q->State != QuestState::Active) return false;

    auto* obj = q->GetObjective(objectiveId);
    if (!obj || obj->IsCompleted) return false;

    obj->CurrentCount = std::clamp(obj->CurrentCount + amount, 0, obj->RequiredCount);
    if (obj->CurrentCount >= obj->RequiredCount) {
        obj->IsCompleted = true;
    }

    if (OnObjectiveUpdated) {
        OnObjectiveUpdated(questId, objectiveId);
    }

    // Auto complete quest if all objectives are finished
    if (q->AreAllObjectivesComplete()) {
        CompleteQuest(questId);
    }

    return true;
}

bool QuestManager::SetObjectiveProgress(const std::string& questId, const std::string& objectiveId, int count) {
    auto* q = GetQuest(questId);
    if (!q || q->State != QuestState::Active) return false;

    auto* obj = q->GetObjective(objectiveId);
    if (!obj) return false;

    obj->CurrentCount = std::clamp(count, 0, obj->RequiredCount);
    obj->IsCompleted = (obj->CurrentCount >= obj->RequiredCount);

    if (OnObjectiveUpdated) {
        OnObjectiveUpdated(questId, objectiveId);
    }

    if (q->AreAllObjectivesComplete()) {
        CompleteQuest(questId);
    }

    return true;
}

bool QuestManager::CompleteObjective(const std::string& questId, const std::string& objectiveId) {
    auto* q = GetQuest(questId);
    if (!q) return false;
    auto* obj = q->GetObjective(objectiveId);
    if (!obj) return false;
    return SetObjectiveProgress(questId, objectiveId, obj->RequiredCount);
}

bool QuestManager::CompleteQuest(const std::string& questId) {
    auto* q = GetQuest(questId);
    if (!q) return false;

    q->State = QuestState::Completed;
    for (auto& obj : q->Objectives) {
        obj.CurrentCount = obj.RequiredCount;
        obj.IsCompleted = true;
    }

    if (OnQuestCompleted) {
        OnQuestCompleted(questId);
    }

    // Auto-chain next quest if specified
    if (!q->NextQuestId.empty()) {
        StartQuest(q->NextQuestId);
    }

    return true;
}

bool QuestManager::FailQuest(const std::string& questId) {
    auto* q = GetQuest(questId);
    if (!q) return false;

    q->State = QuestState::Failed;
    if (OnQuestFailed) {
        OnQuestFailed(questId);
    }
    return true;
}

Quest* QuestManager::GetQuest(const std::string& questId) {
    auto it = m_Quests.find(questId);
    return it != m_Quests.end() ? &it->second : nullptr;
}

const Quest* QuestManager::GetQuest(const std::string& questId) const {
    auto it = m_Quests.find(questId);
    return it != m_Quests.end() ? &it->second : nullptr;
}

std::vector<const Quest*> QuestManager::GetActiveQuests() const {
    std::vector<const Quest*> active;
    for (const auto& id : m_QuestOrder) {
        auto it = m_Quests.find(id);
        if (it != m_Quests.end() && it->second.State == QuestState::Active) {
            active.push_back(&it->second);
        }
    }
    return active;
}

std::vector<const Quest*> QuestManager::GetAllQuests() const {
    std::vector<const Quest*> all;
    for (const auto& id : m_QuestOrder) {
        auto it = m_Quests.find(id);
        if (it != m_Quests.end()) {
            all.push_back(&it->second);
        }
    }
    return all;
}

QuestState QuestManager::GetQuestState(const std::string& questId) const {
    const auto* q = GetQuest(questId);
    return q ? q->State : QuestState::NotStarted;
}

bool QuestManager::IsQuestActive(const std::string& questId) const {
    return GetQuestState(questId) == QuestState::Active;
}

bool QuestManager::IsQuestCompleted(const std::string& questId) const {
    return GetQuestState(questId) == QuestState::Completed;
}

} // namespace Hela
