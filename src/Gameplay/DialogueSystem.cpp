#include "DialogueSystem.h"
#include "QuestSystem.h"
#include "../Audio/AudioEngine.h"
#include "../Core/Localization.h"
#include <imgui.h>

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

} // namespace

// =============================================================================
// DialogueAsset Implementation
// =============================================================================

bool DialogueAsset::Load(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) return false;

    Clear();
    std::string line;
    DialogueNode currentNode;
    bool inNode = false;

    while (std::getline(file, line)) {
        std::string trimmed = Trim(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';') continue;

        if (trimmed.rfind("HELA_DIALOGUE_FILE", 0) == 0) {
            continue;
        } else if (trimmed.rfind("NAME ", 0) == 0) {
            Name = Trim(trimmed.substr(5));
        } else if (trimmed.rfind("START_NODE ", 0) == 0) {
            StartNodeId = Trim(trimmed.substr(11));
        } else if (trimmed.rfind("NODE ", 0) == 0) {
            if (inNode && !currentNode.Id.empty()) {
                Nodes[currentNode.Id] = currentNode;
            }
            currentNode = DialogueNode();
            currentNode.Id = Trim(trimmed.substr(5));
            inNode = true;
        } else if (inNode) {
            if (trimmed.rfind("SPEAKER ", 0) == 0) {
                currentNode.Speaker = Trim(trimmed.substr(8));
            } else if (trimmed.rfind("TEXT ", 0) == 0) {
                currentNode.Text = Trim(trimmed.substr(5));
            } else if (trimmed.rfind("AUDIO ", 0) == 0) {
                currentNode.AudioFile = Trim(trimmed.substr(6));
            } else if (trimmed.rfind("NEXT ", 0) == 0) {
                currentNode.NextNodeId = Trim(trimmed.substr(5));
            } else if (trimmed.rfind("EVENT ", 0) == 0) {
                currentNode.TriggerEvent = Trim(trimmed.substr(6));
            } else if (trimmed.rfind("CHOICE ", 0) == 0) {
                std::string choiceDef = Trim(trimmed.substr(7));
                std::vector<std::string> parts = Split(choiceDef, '|');
                if (!parts.empty()) {
                    DialogueChoice choice;
                    choice.Text = parts[0];
                    if (parts.size() > 1) choice.TargetNodeId = parts[1];
                    if (parts.size() > 2 && !parts[2].empty()) {
                        // Quest condition format: quest_id:state (e.g. main_quest:1)
                        auto condParts = Split(parts[2], ':');
                        choice.RequiredQuestId = condParts[0];
                        if (condParts.size() > 1) {
                            try {
                                choice.RequiredQuestState = std::stoi(condParts[1]);
                            } catch (...) {
                                choice.RequiredQuestState = 1; // Default to active
                            }
                        }
                    }
                    if (parts.size() > 3) {
                        choice.TriggerEvent = parts[3];
                    }
                    currentNode.Choices.push_back(choice);
                }
            }
        }
    }

    if (inNode && !currentNode.Id.empty()) {
        Nodes[currentNode.Id] = currentNode;
    }

    return !Nodes.empty();
}

bool DialogueAsset::Save(const std::string& filepath) const {
    std::filesystem::path p(filepath);
    if (p.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
    }

    std::ofstream out(filepath);
    if (!out.is_open()) return false;

    out << "HELA_DIALOGUE_FILE 1.0\n";
    out << "NAME " << (Name.empty() ? p.stem().string() : Name) << "\n";
    out << "START_NODE " << StartNodeId << "\n\n";

    for (const auto& [id, node] : Nodes) {
        out << "NODE " << node.Id << "\n";
        if (!node.Speaker.empty()) out << "  SPEAKER " << node.Speaker << "\n";
        if (!node.Text.empty()) out << "  TEXT " << node.Text << "\n";
        if (!node.AudioFile.empty()) out << "  AUDIO " << node.AudioFile << "\n";
        if (!node.NextNodeId.empty()) out << "  NEXT " << node.NextNodeId << "\n";
        if (!node.TriggerEvent.empty()) out << "  EVENT " << node.TriggerEvent << "\n";
        for (const auto& c : node.Choices) {
            out << "  CHOICE " << c.Text << " | " << c.TargetNodeId;
            if (!c.RequiredQuestId.empty()) {
                out << " | " << c.RequiredQuestId << ":" << c.RequiredQuestState;
            } else if (!c.TriggerEvent.empty()) {
                out << " | ";
            }
            if (!c.TriggerEvent.empty()) {
                out << " | " << c.TriggerEvent;
            }
            out << "\n";
        }
        out << "\n";
    }

    return true;
}

// =============================================================================
// DialogueManager Implementation
// =============================================================================

DialogueManager::DialogueManager() = default;

bool DialogueManager::StartDialogue(const std::string& filepath, const std::string& startNodeId) {
    if (!m_CurrentAsset.Load(filepath)) {
        return false;
    }
    m_CurrentFilePath = filepath;
    return StartDialogue(m_CurrentAsset, startNodeId);
}

bool DialogueManager::StartDialogue(const DialogueAsset& asset, const std::string& startNodeId) {
    m_CurrentAsset = asset;
    std::string targetStart = !startNodeId.empty() ? startNodeId : m_CurrentAsset.StartNodeId;
    if (targetStart.empty() || !m_CurrentAsset.HasNode(targetStart)) {
        if (!m_CurrentAsset.Nodes.empty()) {
            targetStart = m_CurrentAsset.Nodes.begin()->first;
        } else {
            return false;
        }
    }

    m_IsActive = true;
    JumpToNode(targetStart);
    return true;
}

void DialogueManager::StopDialogue() {
    if (!m_IsActive) return;
    m_IsActive = false;
    m_CurrentNodeId.clear();
    m_CurrentFilePath.clear();
    if (OnDialogueFinished) {
        OnDialogueFinished();
    }
}

const DialogueNode* DialogueManager::GetCurrentNode() const {
    if (!m_IsActive) return nullptr;
    return m_CurrentAsset.GetNode(m_CurrentNodeId);
}

std::string DialogueManager::GetCurrentSpeaker() const {
    const auto* node = GetCurrentNode();
    return node ? node->Speaker : "";
}

std::string DialogueManager::GetCurrentText() const {
    const auto* node = GetCurrentNode();
    return node ? node->Text : "";
}

std::string DialogueManager::GetCurrentAudioFile() const {
    const auto* node = GetCurrentNode();
    return node ? node->AudioFile : "";
}

std::vector<DialogueChoice> DialogueManager::GetAvailableChoices(const QuestManager* questMgr) const {
    std::vector<DialogueChoice> available;
    const auto* node = GetCurrentNode();
    if (!node) return available;

    for (const auto& c : node->Choices) {
        if (!c.RequiredQuestId.empty() && questMgr) {
            QuestState st = questMgr->GetQuestState(c.RequiredQuestId);
            if (c.RequiredQuestState >= 0 && static_cast<int>(st) != c.RequiredQuestState) {
                continue; // Prerequisite quest state not met
            }
        }
        available.push_back(c);
    }
    return available;
}

bool DialogueManager::SelectChoice(size_t index, QuestManager* questMgr) {
    auto choices = GetAvailableChoices(questMgr);
    if (index >= choices.size()) return false;

    const auto& chosen = choices[index];

    // Handle quest-linked event triggers directly if present
    if (!chosen.TriggerEvent.empty()) {
        if (questMgr) {
            if (chosen.TriggerEvent.rfind("start_quest:", 0) == 0) {
                questMgr->StartQuest(chosen.TriggerEvent.substr(12));
            } else if (chosen.TriggerEvent.rfind("complete_quest:", 0) == 0) {
                questMgr->CompleteQuest(chosen.TriggerEvent.substr(15));
            } else if (chosen.TriggerEvent.rfind("advance_quest:", 0) == 0) {
                std::string spec = chosen.TriggerEvent.substr(14);
                auto p = Split(spec, '/');
                if (p.size() >= 2) questMgr->AdvanceObjective(p[0], p[1]);
            }
        }
        if (OnDialogueEvent) {
            OnDialogueEvent(chosen.TriggerEvent);
        }
    }

    if (chosen.TargetNodeId.empty() || chosen.TargetNodeId == "close" || !m_CurrentAsset.HasNode(chosen.TargetNodeId)) {
        StopDialogue();
        return true;
    }

    JumpToNode(chosen.TargetNodeId, questMgr);
    return true;
}

bool DialogueManager::Advance(QuestManager* questMgr) {
    const auto* node = GetCurrentNode();
    if (!node) return false;

    // If node has choices, player must select a choice rather than blindly advancing
    if (!node->Choices.empty()) {
        return false;
    }

    if (node->NextNodeId.empty() || node->NextNodeId == "close" || !m_CurrentAsset.HasNode(node->NextNodeId)) {
        StopDialogue();
        return true;
    }

    JumpToNode(node->NextNodeId, questMgr);
    return true;
}

void DialogueManager::JumpToNode(const std::string& nodeId, QuestManager* questMgr) {
    const auto* node = m_CurrentAsset.GetNode(nodeId);
    if (!node) {
        StopDialogue();
        return;
    }

    m_CurrentNodeId = nodeId;

    // Trigger audio if voice file is provided
    if (!node->AudioFile.empty() && m_AudioEngine) {
        m_AudioEngine->PlayDialogue(node->AudioFile, true);
    }

    // Trigger node-level events
    if (!node->TriggerEvent.empty()) {
        if (questMgr) {
            if (node->TriggerEvent.rfind("start_quest:", 0) == 0) {
                questMgr->StartQuest(node->TriggerEvent.substr(12));
            } else if (node->TriggerEvent.rfind("complete_quest:", 0) == 0) {
                questMgr->CompleteQuest(node->TriggerEvent.substr(15));
            }
        }
        if (OnDialogueEvent) {
            OnDialogueEvent(node->TriggerEvent);
        }
    }

    if (OnNodeChanged) {
        OnNodeChanged(node->Speaker, node->Text);
    }
}

void DialogueManager::RenderHUD(int screenWidth, int screenHeight, QuestManager* questMgr) {
    if (!m_IsActive) return;
    const auto* node = GetCurrentNode();
    if (!node) return;

    float W = static_cast<float>(screenWidth);
    float H = static_cast<float>(screenHeight);

    float boxW = std::min(840.0f, W - 60.0f);
    auto choices = GetAvailableChoices(questMgr);
    float boxH = choices.empty() ? 135.0f : (140.0f + static_cast<float>(choices.size()) * 32.0f);
    float boxX = (W - boxW) * 0.5f;
    float boxY = H - boxH - 45.0f;

    ImGui::SetNextWindowPos(ImVec2(boxX, boxY), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(boxW, boxH), ImGuiCond_Always);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoSavedSettings;

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.08f, 0.06f, 0.13f, 0.94f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.98f, 0.72f, 0.84f, 0.85f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.12f, 0.26f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.86f, 0.42f, 0.62f, 0.92f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.96f, 0.54f, 0.72f, 1.00f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.6f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.0f, 16.0f));

    if (ImGui::Begin("##HelaDialogueHUD", nullptr, flags)) {
        // Speaker Header
        if (!node->Speaker.empty()) {
            ImGui::TextColored(ImVec4(1.00f, 0.84f, 0.52f, 1.0f), "✿ %s", node->Speaker.c_str());
            ImGui::Separator();
            ImGui::Spacing();
        }

        // Subtitle Text
        ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + boxW - 44.0f);
        ImGui::TextColored(ImVec4(0.99f, 0.96f, 0.97f, 1.0f), "%s", node->Text.c_str());
        ImGui::PopTextWrapPos();

        ImGui::Spacing();

        // Choices or Advance Prompt
        if (!choices.empty()) {
            ImGui::Separator();
            std::string promptFmt = Tr("PROMPT_CHOOSE_OPTION", "CHOOSE AN OPTION (Click or press 1-%d):");
            ImGui::TextDisabled(promptFmt.c_str(), static_cast<int>(choices.size()));
            for (size_t i = 0; i < choices.size(); ++i) {
                char btnLabel[256];
                snprintf(btnLabel, sizeof(btnLabel), " [%d] %s ", static_cast<int>(i + 1), choices[i].Text.c_str());
                if (ImGui::Button(btnLabel, ImVec2(-1.0f, 26.0f))) {
                    SelectChoice(i, questMgr);
                    break;
                }
                if (i < 9) {
                    ImGuiKey key = static_cast<ImGuiKey>(ImGuiKey_1 + i);
                    if (ImGui::IsKeyPressed(key, false)) {
                        SelectChoice(i, questMgr);
                        break;
                    }
                }
            }
        } else {
            ImGui::Separator();
            std::string contPrompt = Tr("PROMPT_CONTINUE", "Press [Space], [E], or [Enter] to continue...");
            ImGui::TextDisabled("%s", contPrompt.c_str());
            if (ImGui::IsKeyPressed(ImGuiKey_Space, false) || ImGui::IsKeyPressed(ImGuiKey_E, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
                Advance(questMgr);
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(5);
}

} // namespace Hela
