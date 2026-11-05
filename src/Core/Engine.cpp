#include "Engine.h"
#include "Log.h"
#include <filesystem>
#include <iostream>

namespace Hela {

Engine* Engine::s_Instance = nullptr;

Engine& Engine::Get()
{
    if (!s_Instance)
        s_Instance = new Engine();
    return *s_Instance;
}

Engine::Engine()
{
}

Engine::~Engine()
{
    if (m_Initialized)
        Shutdown();
}

bool Engine::Initialize(const std::string& projectPath)
{
    if (m_Initialized)
        return true;

    m_ProjectPath = projectPath.empty() ? "." : projectPath;
    if (!std::filesystem::exists(m_ProjectPath))
        std::filesystem::create_directories(m_ProjectPath);

    // Try to locate engine root
    if (std::filesystem::exists("assets"))
        m_EnginePath = ".";
    else if (std::filesystem::exists("../assets"))
        m_EnginePath = "..";
    else
        m_EnginePath = ".";

    std::cout << "[HELA ENGINE] Hela Engine v0.4.0 initializing..." << std::endl;
    std::cout << "[HELA ENGINE] Project: " << m_ProjectPath << std::endl;
    std::cout << "[HELA ENGINE] Engine Root: " << m_EnginePath << std::endl;

    m_Initialized = true;
    std::cout << "[HELA OK] Hela Engine initialized successfully" << std::endl;
    return true;
}

void Engine::Shutdown()
{
    if (!m_Initialized)
        return;

    std::cout << "[HELA ENGINE] Shutting down Hela Engine..." << std::endl;
    m_Initialized = false;
}

void Engine::Update(float deltaTime)
{
    (void)deltaTime;
}

void Engine::Render()
{
}

} // namespace Hela
