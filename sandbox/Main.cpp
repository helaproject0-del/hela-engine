#include "Core/Application.h"
#include "Core/Log.h"

class Sandbox : public Agni::Application {
public:
    Sandbox() {
        Agni::Log::Info("Sandbox App Created!");
    }

    ~Sandbox() {
        Agni::Log::Info("Sandbox App Destroyed!");
    }
};

Agni::Application* Agni::CreateApplication() {
    return new Sandbox();
}

int main(int argc, char** argv) {
    Agni::Log::Info("Starting Agni Engine Sandbox...");
    auto app = Agni::CreateApplication();
    app->Run();
    delete app;
    return 0;
}
