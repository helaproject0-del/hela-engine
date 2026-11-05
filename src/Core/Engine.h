#pragma once

#include <memory>
#include <string>

namespace Hela {

class Engine
{
public:
    static Engine& Get();

    Engine();
    ~Engine();

    bool Initialize(const std::string& projectPath = "");
    void Shutdown();
    void Update(float deltaTime);
    void Render();

    bool IsInitialized() const { return m_Initialized; }
    const std::string& GetProjectPath() const { return m_ProjectPath; }
    const std::string& GetEnginePath() const { return m_EnginePath; }

    void SetProjectPath(const std::string& path) { m_ProjectPath = path; }

private:
    static Engine* s_Instance;
    bool m_Initialized = false;
    std::string m_ProjectPath = ".";
    std::string m_EnginePath = ".";
};

} // namespace Hela
