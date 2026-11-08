#include "Localization.h"
#include <fstream>
#include <sstream>
#include <filesystem>
#include <iostream>

namespace Hela {

namespace {

std::string Trim(const std::string& str) {
    size_t first = str.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = str.find_last_not_of(" \t\r\n");
    return str.substr(first, (last - first + 1));
}

} // namespace

Localization& Localization::Get() {
    static Localization instance;
    return instance;
}

Localization::Localization() {
    ScanLocales("assets/locales");
}

void Localization::Clear() {
    m_Translations.clear();
}

bool Localization::LoadLanguageFile(const std::string& langCode, const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) return false;

    std::string line;
    std::string code = langCode;

    while (std::getline(file, line)) {
        std::string trimmed = Trim(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';') continue;

        if (trimmed.rfind("LANG ", 0) == 0 && code.empty()) {
            code = Trim(trimmed.substr(5));
        }

        size_t eqPos = trimmed.find('=');
        if (eqPos != std::string::npos) {
            std::string key = Trim(trimmed.substr(0, eqPos));
            std::string val = Trim(trimmed.substr(eqPos + 1));
            if (!key.empty()) {
                m_Translations[code][key] = val;
            }
        }
    }

    return !m_Translations[code].empty();
}

void Localization::SetLanguage(const std::string& langCode) {
    if (!langCode.empty()) {
        m_CurrentLang = langCode;
    }
}

std::string Localization::Translate(const std::string& key, const std::string& fallback) const {
    // 1. Try active language
    auto langIt = m_Translations.find(m_CurrentLang);
    if (langIt != m_Translations.end()) {
        auto keyIt = langIt->second.find(key);
        if (keyIt != langIt->second.end()) {
            return keyIt->second;
        }
    }

    // 2. Fallback to English ("en_US")
    if (m_CurrentLang != "en_US") {
        auto enIt = m_Translations.find("en_US");
        if (enIt != m_Translations.end()) {
            auto keyIt = enIt->second.find(key);
            if (keyIt != enIt->second.end()) {
                return keyIt->second;
            }
        }
    }

    // 3. Fallback to specified default or original key
    return fallback.empty() ? key : fallback;
}

void Localization::ScanLocales(const std::string& directoryPath) {
    std::error_code ec;
    if (!std::filesystem::exists(directoryPath, ec)) return;

    for (const auto& entry : std::filesystem::directory_iterator(directoryPath, ec)) {
        if (entry.is_regular_file() && entry.path().extension() == ".hela_lang") {
            std::string langCode = entry.path().stem().string();
            LoadLanguageFile(langCode, entry.path().string());
        }
    }
}

std::vector<std::string> Localization::GetAvailableLanguages() const {
    std::vector<std::string> langs;
    for (const auto& [code, _] : m_Translations) {
        langs.push_back(code);
    }
    return langs;
}

} // namespace Hela
