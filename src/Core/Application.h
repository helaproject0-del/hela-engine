#pragma once

namespace Agni {

class Application {
public:
    Application();
    virtual ~Application();

    void Run();
};

// To be defined in Client/Sandbox
Application* CreateApplication();

} // namespace Agni
