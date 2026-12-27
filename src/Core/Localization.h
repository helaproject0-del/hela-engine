#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace Hela {

class Localization {
public:
    static Localization& Get();

    // Load a .hela_lang translation file for a given language code (e.g. "en_US", "si_LK")
    bool LoadLanguageFile(const std::string& langCode, const std::string& filepath);

    // Set current active language
    void SetLanguage(const std::string& langCode);
    [[nodiscard]] const std::string& GetLanguage() const noexcept { return m_CurrentLang; }

    // Translate a key; returns key itself or fallback if key not found
    [[nodiscard]] std::string Translate(const std::string& key, const std::string& fallback = "") const;

    // Scan a locales directory (e.g. "assets/locales") and load all .hela_lang files
    void ScanLocales(const std::string& directoryPath = "assets/locales");

    [[nodiscard]] std::vector<std::string> GetAvailableLanguages() const;
    void Clear();

private:
    Localization();
    ~Localization() = default;

    std::string m_CurrentLang = "en_US";
    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> m_Translations; // lang -> (key -> value)
};

// Convenience shorthand
inline std::string Tr(const std::string& key, const std::string& fallback = "") {
    return Localization::Get().Translate(key, fallback);
}

} // namespace Hela
